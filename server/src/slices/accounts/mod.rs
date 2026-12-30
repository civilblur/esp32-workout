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
use crate::slices::db::{
    Change, Credential, LoggedChange, Owner, Reader, Store, StoreError, sealed,
};
use crate::slices::streams::Streams;
use serde_json::json;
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
        let now = self.clock.now_ms();
        let id = self.db.lock().write(now, |tx| {
            if store::count(tx)? > 0 {
                return Err(AccountError::AlreadySetUp);
            }
            let id = store::create(tx, &name, &phc, now)?.ok_or(AccountError::AlreadySetUp)?;
            Ok((id, vec![created(id, &name, &phc, now, "setup".into())]))
        })?;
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
            let mut conn = self.db.lock();
            for session in conn.bookkeeping(|b| store::purge_expired_sessions(b, now))? {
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
        let mut conn = self.db.lock();
        if store::password_hash(&conn, account_id)?.as_deref() != Some(phc) {
            return Ok(None);
        }
        let old = old_cookie.map(sha256_hex);
        conn.bookkeeping(|b| {
            store::create_session(b, account_id, &sha256_hex(&token), expires)?;
            // The browser drops the old cookie for the new one, so nothing could log that session out.
            if let Some(old) = &old {
                store::delete_session(b, old)?;
            }
            Ok(())
        })?;
        if let Some(old) = &old {
            self.streams.close_session(old);
        }
        Ok(Some((token, expires)))
    }

    /// Ends the session of this cookie's token, if there is one; its streams close.
    pub fn logout(&self, cookie_token: &str) -> Result<(), StoreError> {
        let hash = sha256_hex(cookie_token);
        let mut conn = self.db.lock();
        conn.bookkeeping(|b| store::delete_session(b, &hash))?;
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
        let now = self.clock.now_ms();
        let made = self.db.lock().write(now, |tx| {
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(AccountError::Unauthorized);
            }
            let made = store::create(tx, &name, &phc, now)?;
            let changes = made
                .map(|id| vec![created(id, &name, &phc, now, who.id_scope())])
                .unwrap_or_default();
            Ok((made, changes))
        })?;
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
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let ended = conn.write(now, |tx| {
            // Removed, logged out or changed from another session while the hashes ran: nothing is written.
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(AccountError::Unauthorized);
            }
            if store::password_hash(tx, who.account_id)?.as_deref() != Some(old.as_str()) {
                return Err(AccountError::BadLogin);
            }
            store::set_password(tx, who.account_id, &new)?;
            let ended = store::delete_other_sessions(tx, who.account_id, &who.session_hash)?;
            let change = Change {
                owner: Owner::Accounts,
                kind: "password",
                by: who.id_scope(),
                body: json!({"id": who.account_id, "password_hash": new}),
            };
            Ok((ended, vec![change]))
        })?;
        for session in ended {
            self.streams.close_session(&session);
        }
        Ok(())
    }

    /// W19: its sessions end with it, and with them the pairing codes they issued (W42). Paired devices belong to the
    /// server and stay. Under one lock: of two accounts removing each other, only one can win, so one always remains.
    pub fn remove(&self, who: &WebSession, username: &str) -> Result<(), AccountError> {
        let name = username.to_lowercase();
        let now = self.clock.now_ms();
        let ended = self.db.lock().write(now, |tx| {
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(AccountError::Unauthorized);
            }
            if name == who.username {
                return Err(AccountError::CannotRemoveSelf);
            }
            let ended = store::session_hashes(tx, &name)?;
            let Some((id, _)) = store::find(tx, &name)? else {
                return Err(AccountError::NotFound);
            };
            store::remove(tx, &name)?;
            let change = Change {
                owner: Owner::Accounts,
                kind: "removed",
                by: who.id_scope(),
                body: json!({"id": id, "username": name}),
            };
            Ok((ended, vec![change]))
        })?;
        for session in ended {
            self.streams.close_session(&session);
        }
        Ok(())
    }

    /// Replays an `accounts` change log entry (a restore): `created` with its id, `password`, `removed` by id.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> {
        let bad = |what: &str| StoreError::Internal(format!("change log entry {}: {what}", e.n));
        let b = &e.body;
        let id = b["id"].as_i64().ok_or_else(|| bad("no id"))?;
        let text = |key: &str| {
            b[key]
                .as_str()
                .map(str::to_string)
                .ok_or_else(|| bad(&format!("no {key}")))
        };
        self.db.lock().replay(e.n, |tx| match e.kind.as_str() {
            "created" => store::insert_with_id(
                tx,
                id,
                &text("username")?,
                &text("password_hash")?,
                b["created_at_ms"].as_i64().unwrap_or(0),
            ),
            "password" => store::set_password(tx, id, &text("password_hash")?),
            "removed" => store::remove_by_id(tx, id),
            other => Err(bad(&format!("unknown kind {other}"))),
        })
    }

    /// Ends every web login (a restore: everyone logs in again). Bookkeeping, not logged.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn end_all_logins(&self) -> Result<usize, StoreError> {
        self.db.lock().bookkeeping(store::delete_all_sessions)
    }
}

/// An account with this id, logged, for other slices' tests that need one (an MCP token's holder, say).
#[cfg(test)]
pub(in crate::slices) fn insert_for_tests(db: &Store, id: i64, username: &str) {
    db.lock()
        .write(1, |tx| {
            store::insert_with_id(tx, id, username, "phc", 1)?;
            Ok::<_, StoreError>(((), vec![created(id, username, "phc", 1, "test".into())]))
        })
        .unwrap();
}

/// The change log entry of a new account (the hash, never the password).
fn created(id: i64, username: &str, phc: &str, now_ms: i64, by: String) -> Change {
    Change {
        owner: Owner::Accounts,
        kind: "created",
        by,
        body: json!({"id": id, "username": username, "password_hash": phc, "created_at_ms": now_ms}),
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

    fn logged_fixture(name: &str) -> Fixture {
        let db = crate::slices::db::test_support::logged_store(name);
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        let accounts = Accounts::new(db, clock.clone(), streams, Some("t".repeat(16))).unwrap();
        Fixture { accounts, clock }
    }

    fn fresh() -> Accounts {
        let db = Arc::new(Store::enforcing_for_tests().unwrap());
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        Accounts::new(db, clock, streams, None).unwrap()
    }

    fn rows(a: &Accounts) -> Vec<(i64, String, String, i64)> {
        store::rows_for_tests(&a.db.lock())
    }

    fn replay_all(from: &Accounts, to: &Accounts) {
        for e in crate::slices::db::test_support::logged(&from.db) {
            if e.owner == crate::slices::db::Owner::Accounts {
                to.replay(&e).unwrap();
            }
        }
    }

    #[tokio::test]
    async fn setup_logs_created() {
        use crate::slices::db::{Owner, test_support::last_of};
        let f = logged_fixture("setup");
        two_sessions(&f.accounts).await;
        let e = last_of(&f.accounts.db, Owner::Accounts, "created");
        assert_eq!(e.body["username"], "guest");
        assert!(
            e.body["password_hash"]
                .as_str()
                .unwrap()
                .starts_with("$argon2")
        );
        assert!(!e.body.to_string().contains("secret1"));
        let first = crate::slices::db::test_support::logged(&f.accounts.db)
            .into_iter()
            .find(|e| e.owner == Owner::Accounts)
            .unwrap();
        assert_eq!(first.by, "setup");
        assert_eq!(first.body["username"], "owner");
    }

    #[tokio::test]
    async fn change_password_logs_password_and_remove_logs_removed() {
        use crate::slices::db::{Owner, test_support::last_of};
        let f = logged_fixture("password");
        let (owner, guest) = two_sessions(&f.accounts).await;
        f.accounts
            .change_password(&guest, "secret1".into(), "secret2".into())
            .await
            .unwrap();
        let e = last_of(&f.accounts.db, Owner::Accounts, "password");
        assert_eq!(e.body["id"], guest.account_id());
        assert!(!e.body.to_string().contains("secret2"));
        f.accounts.remove(&owner, "guest").unwrap();
        let e = last_of(&f.accounts.db, Owner::Accounts, "removed");
        assert_eq!(e.body["username"], "guest");
        assert_eq!(e.by, format!("web:{}", owner.account_id()));
    }

    #[tokio::test]
    async fn replay_of_accounts_matches_the_original() {
        let f = logged_fixture("replay");
        let (owner, guest) = two_sessions(&f.accounts).await;
        f.accounts
            .change_password(&guest, "secret1".into(), "secret2".into())
            .await
            .unwrap();
        f.accounts.remove(&owner, "guest").unwrap();
        f.accounts
            .create(&owner, "late".into(), "secret3".into())
            .await
            .unwrap();
        let copy = fresh();
        replay_all(&f.accounts, &copy);
        assert_eq!(rows(&copy), rows(&f.accounts));
    }

    #[tokio::test]
    async fn a_login_logs_nothing() {
        let f = logged_fixture("login");
        two_sessions(&f.accounts).await;
        let before = crate::slices::db::test_support::logged(&f.accounts.db).len();
        let s = f
            .accounts
            .login("owner".into(), "secret1".into(), None)
            .await
            .unwrap();
        f.accounts.logout(&s.token).unwrap();
        assert_eq!(
            crate::slices::db::test_support::logged(&f.accounts.db).len(),
            before
        );
    }

    #[tokio::test]
    async fn end_all_logins_ends_every_session() {
        let f = logged_fixture("endall");
        let (owner, guest) = two_sessions(&f.accounts).await;
        assert_eq!(f.accounts.end_all_logins().unwrap(), 2);
        assert!(!seams::session_exists(&f.accounts, owner.session_hash()).unwrap());
        assert!(!seams::session_exists(&f.accounts, guest.session_hash()).unwrap());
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
