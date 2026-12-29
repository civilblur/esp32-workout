//! Passwords, cookies, the login limiter and the auth extractors (R23–R25, R39, R40, R49).

use crate::api::AppState;
use crate::api::error::ApiError;
use crate::ids::sha256_hex;
use crate::slices::accounts::store as accounts;
use crate::store::devices;
use argon2::password_hash::{PasswordHash, PasswordHasher, PasswordVerifier, SaltString};
use argon2::{Algorithm, Argon2, Params, Version};
use axum::extract::FromRequestParts;
use axum::http::request::Parts;
use axum::http::{HeaderMap, StatusCode, header};
use rand::RngCore;
use rusqlite::Connection;
use std::collections::HashMap;
use std::sync::Mutex;
use std::time::Duration;
use tokio::sync::Semaphore;

pub const SESSION_COOKIE: &str = "sibyl_session";
pub const SESSION_MS: i64 = 2_592_000_000;

const WINDOW_MS: i64 = 900_000;
const MAX_FAILURES: usize = 5;

fn argon2() -> Argon2<'static> {
    // R39: pinned, so a crate update cannot change them silently.
    Argon2::new(
        Algorithm::Argon2id,
        Version::V0x13,
        Params::new(19_456, 2, 1, None).expect("argon2 parameters"),
    )
}

/// An argon2id PHC string with a fresh random 16-byte salt.
pub fn hash_password(pw: &str) -> String {
    let mut salt = [0u8; 16];
    rand::rng().fill_bytes(&mut salt);
    let salt = SaltString::encode_b64(&salt).expect("salt");
    argon2()
        .hash_password(pw.as_bytes(), &salt)
        .expect("argon2 hash")
        .to_string()
}

/// Constant-time check; the parameters are read from the PHC string itself.
pub fn verify_password(pw: &str, phc: &str) -> bool {
    match PasswordHash::new(phc) {
        Ok(parsed) => Argon2::default()
            .verify_password(pw.as_bytes(), &parsed)
            .is_ok(),
        Err(_) => false,
    }
}

/// Argon2 runs at most this many at a time: each takes 19 MiB and a core, and the blocking pool alone would let
/// a burst of logins start hundreds.
pub static ARGON2_SLOTS: Semaphore = Semaphore::const_new(4);

/// The longest a request waits for a slot before it is answered 503 `busy`, so the queue cannot grow without end.
const ARGON2_WAIT: Duration = Duration::from_secs(5);

/// Runs an argon2 call on the blocking pool, so it never stalls the async workers. The slot goes with the call:
/// a request that is dropped keeps it until its hash is done.
async fn off_worker<T: Send + 'static>(
    work: impl FnOnce() -> T + Send + 'static,
) -> Result<T, ApiError> {
    let slot = tokio::time::timeout(ARGON2_WAIT, ARGON2_SLOTS.acquire())
        .await
        .map_err(|_| busy())?
        .map_err(hash_failed)?;
    tokio::task::spawn_blocking(move || {
        let _slot = slot;
        work()
    })
    .await
    .map_err(hash_failed)
}

fn busy() -> ApiError {
    ApiError::new(
        StatusCode::SERVICE_UNAVAILABLE,
        "busy",
        "the server is busy, try again",
    )
}

fn hash_failed(e: impl std::fmt::Display) -> ApiError {
    eprintln!("password hashing failed: {e}");
    ApiError::internal()
}

pub async fn hash_password_blocking(pw: String) -> Result<String, ApiError> {
    off_worker(move || hash_password(&pw)).await
}

pub async fn verify_password_blocking(pw: String, phc: String) -> Result<bool, ApiError> {
    off_worker(move || verify_password(&pw, &phc)).await
}

static DUMMY: std::sync::OnceLock<String> = std::sync::OnceLock::new();

/// A hash nobody knows the password of: an unknown user name costs the same time as a wrong password (R39).
pub fn dummy_hash() -> &'static str {
    DUMMY.get_or_init(|| hash_password(&crate::ids::random_hex(16)))
}

/// True once the dummy hash exists (it is made when the server state is built, not on the first unknown login).
pub fn dummy_ready() -> bool {
    DUMMY.get().is_some()
}

pub fn session_cookie(token: &str) -> String {
    format!(
        "{SESSION_COOKIE}={token}; HttpOnly; SameSite=Lax; Path=/; Max-Age={}",
        SESSION_MS / 1000
    )
}

pub fn cleared_cookie() -> String {
    format!("{SESSION_COOKIE}=; HttpOnly; SameSite=Lax; Path=/; Max-Age=0")
}

pub fn cookie_value(headers: &HeaderMap, name: &str) -> Option<String> {
    for h in headers.get_all(header::COOKIE) {
        let Ok(s) = h.to_str() else { continue };
        for part in s.split(';') {
            if let Some((k, v)) = part.trim().split_once('=')
                && k == name
            {
                return Some(v.to_string());
            }
        }
    }
    None
}

/// Exactly 64 lowercase hex characters (R40).
fn is_token(s: &str) -> bool {
    s.len() == 64
        && s.bytes()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
}

fn bearer(headers: &HeaderMap) -> Option<&str> {
    headers
        .get(header::AUTHORIZATION)?
        .to_str()
        .ok()?
        .strip_prefix("Bearer ")
}

/// At most 5 login attempts per lowercased user name in a sliding 15 minutes (R25, R49). An attempt is
/// recorded before its password is verified, so concurrent guesses cannot exceed the limit. Names of existing
/// accounts are kept apart from the rest and never dropped, so made-up names cannot reset an account's lockout.
#[derive(Default)]
pub struct LoginLimiter {
    names: Mutex<Names>,
}

#[derive(Default)]
struct Names {
    /// Existing accounts: bounded by their number.
    accounts: HashMap<String, Vec<i64>>,
    /// Names no account has: capped.
    unknown: HashMap<String, Vec<i64>>,
}

/// The most unknown user names the limiter remembers; the least recently tried are dropped first.
const MAX_UNKNOWN: usize = 1024;

impl LoginLimiter {
    pub fn new() -> LoginLimiter {
        LoginLimiter::default()
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, Names> {
        self.names.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn prune(map: &mut HashMap<String, Vec<i64>>, now_ms: i64) {
        map.retain(|_, v| {
            v.retain(|t| *t > now_ms - WINDOW_MS);
            !v.is_empty()
        });
    }

    /// Refuses (false) when the name already has 5 attempts in the window; otherwise records this one.
    /// `is_account` says whether an account has this name.
    pub fn try_begin(&self, user: &str, is_account: bool, now_ms: i64) -> bool {
        let mut guard = self.lock();
        let n = &mut *guard;
        Self::prune(&mut n.accounts, now_ms);
        Self::prune(&mut n.unknown, now_ms);
        let map = if is_account {
            // Attempts made before the account existed still count.
            if let Some(v) = n.unknown.remove(user) {
                n.accounts.entry(user.to_string()).or_default().extend(v);
            }
            &mut n.accounts
        } else {
            &mut n.unknown
        };
        if let Some(v) = map.get_mut(user) {
            if v.len() >= MAX_FAILURES {
                return false;
            }
            v.push(now_ms);
            return true;
        }
        if !is_account && map.len() >= MAX_UNKNOWN {
            let oldest = map
                .iter()
                .min_by_key(|(_, v)| v.last().copied().unwrap_or(i64::MIN))
                .map(|(k, _)| k.clone());
            if let Some(k) = oldest {
                map.remove(&k);
            }
        }
        map.insert(user.to_string(), vec![now_ms]);
        true
    }

    /// Gives back the attempt `try_begin` recorded at `now_ms` (an internal error, not a wrong guess).
    pub fn release(&self, user: &str, now_ms: i64) {
        let mut guard = self.lock();
        let n = &mut *guard;
        for map in [&mut n.accounts, &mut n.unknown] {
            if let Some(v) = map.get_mut(user) {
                if let Some(i) = v.iter().rposition(|t| *t == now_ms) {
                    v.remove(i);
                }
                if v.is_empty() {
                    map.remove(user);
                }
            }
        }
    }

    pub fn succeeded(&self, user: &str) {
        let mut n = self.lock();
        n.accounts.remove(user);
        n.unknown.remove(user);
    }

    pub fn len(&self) -> usize {
        let n = self.lock();
        n.accounts.len() + n.unknown.len()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }
}

pub struct AccountAuth {
    pub account_id: i64,
    pub username: String,
    pub session_hash: String,
    pub expires_at_ms: i64,
}

pub struct DeviceAuth {
    pub device_id: i64,
}

pub enum AnyAuth {
    Account(AccountAuth),
    Device(DeviceAuth),
}

fn account_from(parts: &Parts, state: &AppState) -> Result<AccountAuth, ApiError> {
    let token = cookie_value(&parts.headers, SESSION_COOKIE).ok_or_else(ApiError::unauthorized)?;
    if !is_token(&token) {
        return Err(ApiError::unauthorized());
    }
    let session_hash = sha256_hex(&token);
    let now = state.clock.now_ms();
    let found = accounts::session_account(&state.store.lock(), &session_hash, now)?;
    let (account_id, username, expires_at_ms) = found.ok_or_else(ApiError::unauthorized)?;
    Ok(AccountAuth {
        account_id,
        username,
        session_hash,
        expires_at_ms,
    })
}

/// The session that authorised the request still exists. A handler that waits between auth and its write (a
/// body, a hash) calls this under the same store lock as the write.
pub fn require_session(c: &Connection, auth: &AccountAuth, now_ms: i64) -> Result<(), ApiError> {
    accounts::session_account(c, &auth.session_hash, now_ms)?
        .map(|_| ())
        .ok_or_else(ApiError::unauthorized)
}

// Legacy until plan 1 Task 6 (`accounts::WebSession`): the session check `require_session` does, as a credential.
impl crate::slices::db::sealed::Sealed for AccountAuth {}

impl crate::slices::db::Credential for AccountAuth {
    fn is_live(
        &self,
        r: &crate::slices::db::Reader<'_>,
        now_ms: i64,
    ) -> Result<bool, crate::slices::db::StoreError> {
        Ok(accounts::session_account(r.conn(), &self.session_hash, now_ms)?.is_some())
    }

    fn id_scope(&self) -> String {
        format!("web:{}", self.account_id)
    }
}

// Legacy until plan 1 Task 7 (`devices::DeviceAuth`): the device is still paired.
impl crate::slices::db::sealed::Sealed for DeviceAuth {}

impl crate::slices::db::Credential for DeviceAuth {
    fn is_live(
        &self,
        r: &crate::slices::db::Reader<'_>,
        _now_ms: i64,
    ) -> Result<bool, crate::slices::db::StoreError> {
        devices::is_live(r.conn(), self.device_id)
    }

    fn id_scope(&self) -> String {
        format!("device:{}", self.device_id)
    }
}

fn device_from(parts: &Parts, state: &AppState) -> Result<DeviceAuth, ApiError> {
    let token = bearer(&parts.headers).ok_or_else(ApiError::unauthorized)?;
    if !is_token(token) {
        return Err(ApiError::unauthorized());
    }
    let hash = sha256_hex(token);
    let now = state.clock.now_ms();
    let conn = state.store.lock();
    let device_id = devices::by_token(&conn, &hash)?.ok_or_else(ApiError::unauthorized)?;
    devices::touch(&conn, device_id, now)?;
    Ok(DeviceAuth { device_id })
}

impl FromRequestParts<AppState> for AccountAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        account_from(parts, state)
    }
}

impl FromRequestParts<AppState> for DeviceAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        device_from(parts, state)
    }
}

impl FromRequestParts<AppState> for AnyAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        // A request that presents a bearer header is judged as a device, never falling back to a cookie.
        if parts.headers.contains_key(header::AUTHORIZATION) {
            device_from(parts, state).map(AnyAuth::Device)
        } else {
            account_from(parts, state).map(AnyAuth::Account)
        }
    }
}

/// Equal-length-first, then a constant-time fold (R40).
pub fn constant_time_eq(a: &str, b: &str) -> bool {
    a.len() == b.len()
        && a.bytes()
            .zip(b.bytes())
            .fold(0u8, |acc, (x, y)| acc | (x ^ y))
            == 0
}
