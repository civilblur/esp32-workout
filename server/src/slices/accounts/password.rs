//! Password hashing (R39): argon2id with pinned parameters, off the async workers and off the store lock.

use super::AccountError;
use argon2::password_hash::{PasswordHash, PasswordHasher, PasswordVerifier, SaltString};
use argon2::{Algorithm, Argon2, Params, Version};
use rand::RngCore;
use std::time::Duration;
use tokio::sync::Semaphore;

fn argon2() -> Argon2<'static> {
    // R39: pinned, so a crate update cannot change them silently.
    Argon2::new(
        Algorithm::Argon2id,
        Version::V0x13,
        Params::new(19_456, 2, 1, None).expect("argon2 parameters"),
    )
}

/// An argon2id PHC string with a fresh random 16-byte salt.
pub(super) fn hash_password(pw: &str) -> String {
    let mut salt = [0u8; 16];
    rand::rng().fill_bytes(&mut salt);
    let salt = SaltString::encode_b64(&salt).expect("salt");
    argon2()
        .hash_password(pw.as_bytes(), &salt)
        .expect("argon2 hash")
        .to_string()
}

/// Constant-time check; the parameters are read from the PHC string itself.
pub(super) fn verify_password(pw: &str, phc: &str) -> bool {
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
) -> Result<T, AccountError> {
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

fn busy() -> AccountError {
    AccountError::Busy
}

fn hash_failed(e: impl std::fmt::Display) -> AccountError {
    eprintln!("password hashing failed: {e}");
    AccountError::Internal
}

pub(super) async fn hash_password_blocking(pw: String) -> Result<String, AccountError> {
    off_worker(move || hash_password(&pw)).await
}

pub(super) async fn verify_password_blocking(
    pw: String,
    phc: String,
) -> Result<bool, AccountError> {
    off_worker(move || verify_password(&pw, &phc)).await
}

static DUMMY: std::sync::OnceLock<String> = std::sync::OnceLock::new();

/// A hash nobody knows the password of: an unknown user name costs the same time as a wrong password (R39).
pub(super) fn dummy_hash() -> &'static str {
    DUMMY.get_or_init(|| hash_password(&crate::ids::random_hex(16)))
}

/// True once the dummy hash exists (it is made when the server state is built, not on the first unknown login).
pub(super) fn dummy_ready() -> bool {
    DUMMY.get().is_some()
}
