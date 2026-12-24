//! Passwords, cookies, the login limiter and the auth extractors (R23–R25, R39, R40, R49).

use crate::api::AppState;
use crate::error::ApiError;
use crate::ids::sha256_hex;
use crate::store::{accounts, devices};
use argon2::password_hash::{PasswordHash, PasswordHasher, PasswordVerifier, SaltString};
use argon2::{Algorithm, Argon2, Params, Version};
use axum::extract::FromRequestParts;
use axum::http::request::Parts;
use axum::http::{HeaderMap, header};
use rand::RngCore;
use std::collections::HashMap;
use std::sync::Mutex;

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
/// recorded before its password is verified, so concurrent guesses cannot exceed the limit.
#[derive(Default)]
pub struct LoginLimiter {
    attempts: Mutex<HashMap<String, Vec<i64>>>,
}

/// The most user names the limiter remembers; the least recently tried are dropped first.
const MAX_TRACKED: usize = 1024;

impl LoginLimiter {
    pub fn new() -> LoginLimiter {
        LoginLimiter::default()
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, HashMap<String, Vec<i64>>> {
        self.attempts.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn prune(map: &mut HashMap<String, Vec<i64>>, now_ms: i64) {
        map.retain(|_, v| {
            v.retain(|t| *t > now_ms - WINDOW_MS);
            !v.is_empty()
        });
    }

    /// Refuses (false) when the name already has 5 attempts in the window; otherwise records this one.
    pub fn try_begin(&self, user: &str, now_ms: i64) -> bool {
        let mut m = self.lock();
        Self::prune(&mut m, now_ms);
        if let Some(v) = m.get_mut(user) {
            if v.len() >= MAX_FAILURES {
                return false;
            }
            v.push(now_ms);
            return true;
        }
        if m.len() >= MAX_TRACKED {
            let oldest = m
                .iter()
                .min_by_key(|(_, v)| v.last().copied().unwrap_or(i64::MIN))
                .map(|(k, _)| k.clone());
            if let Some(k) = oldest {
                m.remove(&k);
            }
        }
        m.insert(user.to_string(), vec![now_ms]);
        true
    }

    /// Gives back the attempt `try_begin` recorded at `now_ms` (an internal error, not a wrong guess).
    pub fn release(&self, user: &str, now_ms: i64) {
        let mut m = self.lock();
        if let Some(v) = m.get_mut(user) {
            if let Some(i) = v.iter().rposition(|t| *t == now_ms) {
                v.remove(i);
            }
            if v.is_empty() {
                m.remove(user);
            }
        }
    }

    pub fn succeeded(&self, user: &str) {
        self.lock().remove(user);
    }

    pub fn len(&self) -> usize {
        self.lock().len()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }
}

pub struct AccountAuth {
    pub account_id: i64,
    pub username: String,
    pub session_hash: String,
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
    let (account_id, username) = found.ok_or_else(ApiError::unauthorized)?;
    Ok(AccountAuth {
        account_id,
        username,
        session_hash,
    })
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
