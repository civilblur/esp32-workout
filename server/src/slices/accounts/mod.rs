//! Owner of `accounts` and `web_sessions`, the login limiter and the setup token (R23–R25, R27, R39, W19): setup,
//! login, logout, the accounts, password changes and removal.
//!
//! Argon2 runs off the async worker and off the store lock, so an account can be removed, or its password changed,
//! while a request waits for a hash. Every write after such a wait checks again under the lock.

mod model;
mod password;
pub mod seams;
mod store;

pub use model::LoginLimiter;
pub use password::ARGON2_SLOTS;

use crate::clock::Clock;
use crate::ids::{random_hex, sha256_hex};
use crate::slices::db::{Credential, Reader, Store, StoreError, sealed};
use crate::slices::streams::Streams;
use std::sync::{Arc, Mutex};

/// How long a web session lasts: 30 days.
pub const SESSION_MS: i64 = 2_592_000_000;

/// A live web session, as `authenticate` found it. Only this slice makes one.
#[derive(Debug, Clone)]
pub struct WebSession {
    account_id: i64,
    username: String,
    session_hash: String,
    expires_at_ms: i64,
}

impl WebSession {
    pub fn account_id(&self) -> i64 {
        self.account_id
    }
    pub fn username(&self) -> &str {
        &self.username
    }
    pub fn session_hash(&self) -> &str {
        &self.session_hash
    }
    pub fn expires_at_ms(&self) -> i64 {
        self.expires_at_ms
    }
}

impl sealed::Sealed for WebSession {}

impl Credential for WebSession {
    /// The session row exists and has not expired at `now_ms` (as `require_session` checked).
    fn is_live(&self, r: &Reader<'_>, now_ms: i64) -> Result<bool, StoreError> {
        Ok(store::session_account(r.conn(), &self.session_hash, now_ms)?.is_some())
    }
    fn id_scope(&self) -> String {
        format!("web:{}", self.account_id)
    }
}

/// A web session known only by its hash: the one that asked for a pairing code (or started a Home Assistant login).
/// It never writes.
#[derive(Debug, Clone)]
pub struct SessionHash {
    hash: String,
}

impl SessionHash {
    pub(in crate::slices) fn new(hash: String) -> SessionHash {
        SessionHash { hash }
    }
}

impl sealed::Sealed for SessionHash {}

impl Credential for SessionHash {
    fn is_live(&self, r: &Reader<'_>, now_ms: i64) -> Result<bool, StoreError> {
        Ok(store::session_account(r.conn(), &self.hash, now_ms)?.is_some())
    }
    fn id_scope(&self) -> String {
        format!("web-session:{}", &self.hash[..self.hash.len().min(16)])
    }
}

/// An account as another slice's credential sees it inside the store lock (an MCP token is made by one): its user
/// name, and a stamp of its password (the first 32 hex of the SHA-256 of the stored hash), which a password change
/// replaces. A credential that saved the stamp ends with the password, as the account's other web sessions do.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AccountStamp {
    pub username: String,
    pub stamp: String,
}

/// The account's stamp, or none when the account is gone. Only a slice can call it (a `Reader` is made only inside
/// `crate::slices`).
pub fn account_stamp(r: &Reader<'_>, account_id: i64) -> Result<Option<AccountStamp>, StoreError> {
    Ok(
        store::name_and_hash(r.conn(), account_id)?.map(|(username, hash)| AccountStamp {
            username,
            stamp: sha256_hex(hash)[..32].to_string(),
        }),
    )
}

/// A new web session: the cookie's token (shown once), who, and when it ends.
#[derive(Debug, Clone)]
pub struct Opened {
    pub token: String,
    pub username: String,
    pub expires_at_ms: i64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum AccountError {
    AlreadySetUp,
    BadSetupToken,
    BadUsername,
    BadPassword,
    RateLimited,
    BadLogin,
    UsernameTaken,
    CannotRemoveSelf,
    NotFound,
    Unauthorized,
    /// No argon2 slot within the wait.
    Busy,
    /// Logged where it happened; never shown.
    Internal,
}

impl From<StoreError> for AccountError {
    fn from(e: StoreError) -> Self {
        eprintln!("internal error: {e}");
        AccountError::Internal
    }
}

pub struct Accounts {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
    streams: Arc<Streams>,
    limiter: LoginLimiter,
    /// The one-time token `setup` demands while no account exists; `None` once one does.
    setup_token: Mutex<Option<String>>,
    /// True when the server made the token itself (so `main` prints it once); false when it came from the environment.
    setup_token_generated: bool,
}

impl Accounts {
    /// `setup_token_env`: `WORKOUTD_SETUP_TOKEN`, used when it has 16 characters or more.
    pub fn new(
        db: Arc<Store>,
        clock: Arc<dyn Clock>,
        streams: Arc<Streams>,
        setup_token_env: Option<String>,
    ) -> Result<Accounts, StoreError> {
        // Made now, not on the first unknown login (R39).
        password::dummy_hash();
        let needs_setup = store::count(&db.lock()).map(|n| n == 0);
        let (token, generated) = match needs_setup {
            Ok(false) => (None, false),
            _ => match setup_token_env {
                Some(t) if t.len() >= 16 => (Some(t), false),
                _ => (Some(random_hex(16)), true),
            },
        };
        Ok(Accounts {
            db,
            clock,
            streams,
            limiter: LoginLimiter::new(),
            setup_token: Mutex::new(token),
            setup_token_generated: generated,
        })
    }

    /// The setup token the server made itself, while no account exists: `main` prints it once.
    pub fn setup_token_to_print(&self) -> Option<String> {
        if !self.setup_token_generated {
            return None;
        }
        self.setup_token
            .lock()
            .unwrap_or_else(|e| e.into_inner())
            .clone()
    }

    pub fn needs_setup(&self) -> Result<bool, StoreError> {
        Ok(store::count(&self.db.lock())? == 0)
    }

    /// The first account. In this order: already set up, the setup token, the name and password; then the hash
    /// (off the lock) and, under one lock, the check again and the insert: two racing first visits cannot both win.
    pub async fn setup(
        &self,
        username: String,
        password: String,
        setup_token: Option<String>,
        old_cookie: Option<&str>,
    ) -> Result<Opened, AccountError> {
        if store::count(&self.db.lock())? > 0 {
            return Err(AccountError::AlreadySetUp);
        }
        let given = setup_token.unwrap_or_default();
        let token_ok = {
            let t = self.setup_token.lock().unwrap_or_else(|e| e.into_inner());
            t.as_deref()
                .is_some_and(|want| model::constant_time_eq(want, &given))
        };
        if !token_ok {
            return Err(AccountError::BadSetupToken);
        }
        let name = model::check_credentials(&username, &password)?;
        let phc = password::hash_password_blocking(password).await?;
        let id = {
            let conn = self.db.lock();
            if store::count(&conn)? > 0 {
                return Err(AccountError::AlreadySetUp);
            }
            store::create(&conn, &name, &phc, self.clock.now_ms())?
                .ok_or(AccountError::AlreadySetUp)?
        };
        *self.setup_token.lock().unwrap_or_else(|e| e.into_inner()) = None;
        let (token, expires_at_ms) = self
            .open_session(old_cookie, id, &phc)?
            .ok_or(AccountError::Internal)?;
        Ok(Opened {
            token,
            username: name,
            expires_at_ms,
        })
    }

    /// A web login (R25, R39): the expired sessions purged, the attempt counted before the password is checked, the
    /// hash off the lock, and the session made only while the account still has that password.
    pub async fn login(
        &self,
        username: String,
        password: String,
        old_cookie: Option<&str>,
    ) -> Result<Opened, AccountError> {
        let name = username.to_lowercase();
        if !model::name_is_possible(&name) {
            // Same time and answer as a wrong password; nothing reaches the limiter.
            password::verify_password_blocking(password, password::dummy_hash().to_string())
                .await?;
            return Err(AccountError::BadLogin);
        }
        let now = self.clock.now_ms();
        let found = {
            let conn = self.db.lock();
            for session in store::purge_expired_sessions(&conn, now)? {
                self.streams.close_session(&session);
            }
            store::find(&conn, &name)
        }?;
        // The attempt is recorded before the password is checked: concurrent guesses cannot exceed the limit.
        if !self.limiter.try_begin(&name, found.is_some(), now) {
            return Err(AccountError::RateLimited);
        }
        // An unknown name verifies against a dummy so timing matches (R39).
        let (account, phc) = match found {
            Some((id, phc)) => (Some(id), phc),
            None => (None, password::dummy_hash().to_string()),
        };
        let ok = match password::verify_password_blocking(password, phc.clone()).await {
            Ok(ok) => ok,
            Err(e) => {
                self.limiter.release(&name, now);
                return Err(e);
            }
        };
        let Some(id) = account.filter(|_| ok) else {
            return Err(AccountError::BadLogin);
        };
        let (token, expires_at_ms) = match self.open_session(old_cookie, id, &phc) {
            Ok(Some(c)) => c,
            Ok(None) => return Err(AccountError::BadLogin),
            Err(e) => {
                self.limiter.release(&name, now);
                return Err(e.into());
            }
        };
        self.limiter.succeeded(&name);
        Ok(Opened {
            token,
            username: name,
            expires_at_ms,
        })
    }

    /// Makes a session for the account in place of the one `old_cookie` names; `None` when the account no longer has
    /// the password hash `phc` (removed, or the password changed). The salt is random, so another account under a
    /// reused id never matches.
    fn open_session(
        &self,
        old_cookie: Option<&str>,
        account_id: i64,
        phc: &str,
    ) -> Result<Option<(String, i64)>, StoreError> {
        let token = random_hex(32);
        let expires = self.clock.now_ms() + SESSION_MS;
        let conn = self.db.lock();
        if store::password_hash(&conn, account_id)?.as_deref() != Some(phc) {
            return Ok(None);
        }
        store::create_session(&conn, account_id, &sha256_hex(&token), expires)?;
        // The browser drops the old cookie for the new one, so nothing could log that session out.
        if let Some(old) = old_cookie {
            let old = sha256_hex(old);
            store::delete_session(&conn, &old)?;
            self.streams.close_session(&old);
        }
        Ok(Some((token, expires)))
    }

    /// Ends the session of this cookie's token, if there is one; its streams close.
    pub fn logout(&self, cookie_token: &str) -> Result<(), StoreError> {
        let hash = sha256_hex(cookie_token);
        let conn = self.db.lock();
        store::delete_session(&conn, &hash)?;
        self.streams.close_session(&hash);
        Ok(())
    }

    /// The live session of a cookie's token, if any.
    pub fn authenticate(&self, cookie_token: &str) -> Result<Option<WebSession>, StoreError> {
        let session_hash = sha256_hex(cookie_token);
        let now = self.clock.now_ms();
        let found = store::session_account(&self.db.lock(), &session_hash, now)?;
        Ok(
            found.map(|(account_id, username, expires_at_ms)| WebSession {
                account_id,
                username,
                session_hash,
                expires_at_ms,
            }),
        )
    }

    pub fn list(&self) -> Result<Vec<String>, StoreError> {
        store::list(&self.db.lock())
    }

    /// Another account; `who` is checked again under the lock, after the hash.
    pub async fn create(
        &self,
        who: &WebSession,
        username: String,
        password: String,
    ) -> Result<String, AccountError> {
        let name = model::check_credentials(&username, &password)?;
        let phc = password::hash_password_blocking(password).await?;
        let made = {
            let conn = self.db.lock();
            let now = self.clock.now_ms();
            if !who.is_live(&Reader::new(&conn), now)? {
                return Err(AccountError::Unauthorized);
            }
            store::create(&conn, &name, &phc, now)?
        };
        made.map(|_| name).ok_or(AccountError::UsernameTaken)
    }

    /// W19: the current password goes through the login limiter; success ends the account's other sessions.
    pub async fn change_password(
        &self,
        who: &WebSession,
        current: String,
        new: String,
    ) -> Result<(), AccountError> {
        let now = self.clock.now_ms();
        if !self.limiter.try_begin(&who.username, true, now) {
            return Err(AccountError::RateLimited);
        }
        let result = self.replace_password(who, current, new).await;
        match &result {
            Ok(()) => self.limiter.succeeded(&who.username),
            // Only a wrong current password counts as a guess.
            Err(AccountError::BadLogin) => {}
            Err(_) => self.limiter.release(&who.username, now),
        }
        result
    }

    async fn replace_password(
        &self,
        who: &WebSession,
        current: String,
        new: String,
    ) -> Result<(), AccountError> {
        let old = store::password_hash(&self.db.lock(), who.account_id)?
            .ok_or(AccountError::Unauthorized)?;
        if !password::verify_password_blocking(current, old.clone()).await? {
            return Err(AccountError::BadLogin);
        }
        model::check_password(&new)?;
        let new = password::hash_password_blocking(new).await?;
        let mut conn = self.db.lock();
        let tx = store::begin(&mut conn)?;
        // Removed, logged out or changed from another session while the hashes ran: nothing is written.
        if !who.is_live(&Reader::new(&tx), self.clock.now_ms())? {
            return Err(AccountError::Unauthorized);
        }
        if store::password_hash(&tx, who.account_id)?.as_deref() != Some(old.as_str()) {
            return Err(AccountError::BadLogin);
        }
        store::set_password(&tx, who.account_id, &new)?;
        let ended = store::delete_other_sessions(&tx, who.account_id, &who.session_hash)?;
        store::commit(tx)?;
        for session in ended {
            self.streams.close_session(&session);
        }
        Ok(())
    }

    /// W19: its sessions end with it, and with them the pairing codes they issued (W42). Paired devices belong to the
    /// server and stay. Under one lock: of two accounts removing each other, only one can win, so one always remains.
    pub fn remove(&self, who: &WebSession, username: &str) -> Result<(), AccountError> {
        let name = username.to_lowercase();
        let conn = self.db.lock();
        if !who.is_live(&Reader::new(&conn), self.clock.now_ms())? {
            return Err(AccountError::Unauthorized);
        }
        if name == who.username {
            return Err(AccountError::CannotRemoveSelf);
        }
        let ended = store::session_hashes(&conn, &name)?;
        if !store::remove(&conn, &name)? {
            return Err(AccountError::NotFound);
        }
        for session in ended {
            self.streams.close_session(&session);
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;

    const T0: i64 = 1_798_106_400_000;

    struct Fixture {
        accounts: Accounts,
        clock: Arc<FixedClock>,
    }

    fn fixture() -> Fixture {
        let db = Arc::new(Store::open_in_memory().unwrap());
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        let accounts = Accounts::new(db, clock.clone(), streams, Some("t".repeat(16))).unwrap();
        Fixture { accounts, clock }
    }

    /// Sets up `owner` / `secret1` and adds `guest` / `secret1`; their sessions.
    async fn two_sessions(a: &Accounts) -> (WebSession, WebSession) {
        let owner = a
            .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
            .await
            .unwrap();
        let owner = a.authenticate(&owner.token).unwrap().unwrap();
        a.create(&owner, "guest".into(), "secret1".into())
            .await
            .unwrap();
        let guest = a
            .login("guest".into(), "secret1".into(), None)
            .await
            .unwrap();
        let guest = a.authenticate(&guest.token).unwrap().unwrap();
        (owner, guest)
    }

    #[tokio::test]
    async fn remove_rechecks_the_session_under_the_lock() {
        let f = fixture();
        let (owner, guest) = two_sessions(&f.accounts).await;
        // Both passed auth; the owner removes the guest first.
        f.accounts.remove(&owner, "guest").unwrap();
        assert_eq!(
            f.accounts.remove(&guest, "owner"),
            Err(AccountError::Unauthorized)
        );
        assert_eq!(f.accounts.list().unwrap(), ["owner"]);
    }

    #[tokio::test]
    async fn change_password_after_removal_writes_nothing() {
        let f = fixture();
        let (owner, guest) = two_sessions(&f.accounts).await;
        let guest_id = guest.account_id();
        f.accounts.remove(&owner, "guest").unwrap();
        // An account made now may take the removed one's id.
        let late = f
            .accounts
            .create(&owner, "late".into(), "secret9".into())
            .await
            .unwrap();
        assert_eq!(late, "late");
        let before = store::password_hash(&f.accounts.db.lock(), guest_id).unwrap();
        let r = f
            .accounts
            .change_password(&guest, "secret1".into(), "secret2".into())
            .await;
        assert!(matches!(
            r,
            Err(AccountError::Unauthorized | AccountError::BadLogin)
        ));
        assert_eq!(
            store::password_hash(&f.accounts.db.lock(), guest_id).unwrap(),
            before
        );
        assert!(
            f.accounts
                .login("late".into(), "secret9".into(), None)
                .await
                .is_ok()
        );
    }

    #[tokio::test]
    async fn an_expired_session_is_not_live() {
        let f = fixture();
        let (owner, _) = two_sessions(&f.accounts).await;
        let at = owner.expires_at_ms();
        let live = |now: i64| {
            owner
                .is_live(&Reader::new(&f.accounts.db.lock()), now)
                .unwrap()
        };
        assert!(live(at - 1));
        assert!(!live(at));
        // And the slice's own clock: past the end, the cookie no longer authenticates.
        f.clock.set(at);
        let token_hash_of = owner.session_hash().to_string();
        assert!(
            store::session_account(&f.accounts.db.lock(), &token_hash_of, at)
                .unwrap()
                .is_none()
        );
    }
}
