//! Test seams of `accounts` (spec "Test seams"): one store call under one lock each, for the race tests, and the
//! credentials and values tests need. Nothing in `src/` uses them (boundary rule 6).

use super::{Accounts, LoginLimiter, WebSession, password, store};
use crate::slices::db::{Change, Owner, StoreError};

/// The account id and password hash of a name.
pub fn find(a: &Accounts, username: &str) -> Result<Option<(i64, String)>, StoreError> {
    store::find(&a.db.lock(), username)
}

/// Removes the account at once (its sessions go with it); false when there is none.
pub fn remove_now(a: &Accounts, username: &str) -> Result<bool, StoreError> {
    a.db.lock().write(a.clock.now_ms(), |tx| {
        let removed = store::remove(tx, username)?;
        Ok::<_, StoreError>((removed, test_change(removed)))
    })
}

/// A change log entry for a seam's write (the seams bypass the entry points, not the log).
fn test_change(wrote: bool) -> Vec<Change> {
    if !wrote {
        return Vec::new();
    }
    vec![Change {
        owner: Owner::Accounts,
        kind: "test",
        by: "test".into(),
        body: serde_json::Value::Null,
    }]
}

/// Makes an account at once with this password hash; `None` when the name is taken.
pub fn create_now(a: &Accounts, username: &str, phc: &str) -> Result<Option<i64>, StoreError> {
    let now = a.clock.now_ms();
    a.db.lock().write(now, |tx| {
        let made = store::create(tx, username, phc, now)?;
        Ok::<_, StoreError>((made, test_change(made.is_some())))
    })
}

/// Sets an account's password hash at once.
pub fn set_hash_now(a: &Accounts, account_id: i64, phc: &str) -> Result<(), StoreError> {
    a.db.lock().write(a.clock.now_ms(), |tx| {
        store::set_password(tx, account_id, phc)?;
        Ok::<_, StoreError>(((), test_change(true)))
    })
}

/// Whether a live session has this token hash.
pub fn session_exists(a: &Accounts, session_hash: &str) -> Result<bool, StoreError> {
    Ok(store::session_account(&a.db.lock(), session_hash, a.clock.now_ms())?.is_some())
}

/// The live session of a cookie's token, as the extractor makes it (panics when there is none).
pub fn web_session(a: &Accounts, cookie_token: &str) -> WebSession {
    a.authenticate(cookie_token)
        .unwrap()
        .expect("a live web session")
}

/// The setup token while no account exists.
pub fn setup_token(a: &Accounts) -> Option<String> {
    a.setup_token
        .lock()
        .unwrap_or_else(|e| e.into_inner())
        .clone()
}

pub fn login_limiter(a: &Accounts) -> &LoginLimiter {
    &a.limiter
}

/// True once the dummy hash exists (made when the accounts are built, not on the first unknown login).
pub fn dummy_ready() -> bool {
    password::dummy_ready()
}
