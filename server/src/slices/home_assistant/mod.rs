//! The server's own Home Assistant login, for the web app only (GLOSSARY "Web Home Assistant login"; plan 6e), and
//! owner of `ha_options` (the board's Home Assistant options, R36) and `<data>/home-assistant.json` (the session
//! file). Every web-session check is `WebSession::is_live` under the store lock, in the same step as the session
//! file's write or erase. Lock order: the `pending` login slot → the store → the session-file lock.

pub mod actions;
pub mod address;
pub mod client;
pub mod entities;
pub mod live;
pub mod log;
pub mod login;
pub mod options;
pub mod rest;
pub mod seams;
pub mod secret;
mod session_file;
mod store;
pub mod url;
pub mod ws;

use crate::clock::Clock;
use crate::slices::accounts::{SessionHash, WebSession};
use crate::slices::db::{
    Change, Credential, Locked, LoggedChange, Owner, Reader, Store, StoreError,
};
use address::AddressPolicy;
use client::HaHandle;
use futures_util::FutureExt;
use login::{Begun, HaError, LoginResult};
use secret::Secret;
use serde_json::{Value, json};
pub use session_file::{HaSessionFile, MadeBy};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::time::Instant;
use url::{normalize_ha_url_for, normalize_syntax};

/// How long a login waits for its two-factor code; after that the code is `login_expired` and another login may
/// replace it.
pub const LOGIN_FLOW_MS: i64 = 5 * 60 * 1000;

/// The login from the server's settings (`WORKOUTD_HA_URL`, `_USERNAME`, `_PASSWORD`), as typed: a bad URL is
/// reported by the login, it does not stop the server.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HaEnvLogin {
    pub url: String,
    pub username: String,
    pub password: Secret,
}

/// What the server does about Home Assistant when it starts.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum StartupChoice {
    UseFile,
    LoginWithEnv,
    Nothing,
}

/// The session file is used when a web login made it (a web login wins over the env login), or unless the env login
/// names another Home Assistant or user.
pub fn startup_choice(file: Option<&HaSessionFile>, env: Option<&HaEnvLogin>) -> StartupChoice {
    match (file, env) {
        (Some(f), Some(_)) if f.made_by == MadeBy::Web => StartupChoice::UseFile,
        (Some(f), Some(e))
            if f.username == e.username
                && normalize_syntax(&e.url).is_ok_and(|url| url == f.url) =>
        {
            StartupChoice::UseFile
        }
        (_, Some(_)) => StartupChoice::LoginWithEnv,
        (Some(_), None) => StartupChoice::UseFile,
        (None, None) => StartupChoice::Nothing,
    }
}

/// The env login's wait after `ha_unreachable` number `attempt` (from 0): 1 s, 2, 4 … capped at 30 s.
pub fn env_retry_delay(attempt: u32) -> Duration {
    Duration::from_secs(1u64.checked_shl(attempt).unwrap_or(u64::MAX).min(30))
}

/// At most one TRY AGAIN (`POST /api/v1/ha/retry`) starts an attempt this often: a second one within it waits out
/// the rest, so the button can't hammer Home Assistant toward an IP ban.
pub const RETRY_EVERY: Duration = Duration::from_secs(5);
/// How long `POST /api/v1/ha/retry` waits for the attempt it started (a login is a few requests of up to 10 s each;
/// past this the page reads the status as it is).
pub const RETRY_WAIT: Duration = Duration::from_secs(15);

/// The env login failures TRY AGAIN runs the env login again for (`env_error`); any other is `nothing`.
pub const RETRYABLE_ENV_ERRORS: [&str; 3] = ["ha_unreachable", "ha_refused", "save_failed"];

/// What `POST /api/v1/ha/retry` did (`result`).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Retry {
    /// An attempt started now (the env login, or the connection task's connect), its backoff reset.
    Tried,
    /// An attempt was already running: nothing more was started.
    Running,
    /// Nothing to try: connected, or logged out with no env login to run.
    Nothing,
    /// The web session ended before anything was started.
    SessionEnded,
}

impl Retry {
    pub fn as_str(self) -> &'static str {
        match self {
            Retry::Tried => "tried",
            Retry::Running => "running",
            Retry::Nothing => "nothing",
            Retry::SessionEnded => "session_ended",
        }
    }
}

/// Where the env login stands.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum EnvPhase {
    /// Not running: before it ran, after it worked, or after a refusal (until a restart or TRY AGAIN).
    Idle,
    /// Its requests are on their way.
    Trying,
    /// Waiting out the backoff after `ha_unreachable`.
    Waiting,
}

/// The env login's phase, and whether it was asked to run once more (`HaState::run_env_login` while it ran): both
/// under one lock, so a request is never lost while a run ends.
struct EnvRun {
    phase: EnvPhase,
    again: bool,
}

/// How `HaState::save` went.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Saved {
    Written,
    /// The env login's tokens were not written: a web login's session file is there, and it wins. They are revoked.
    WebLoginKept,
}

/// A store error counts as ended: nothing is saved for a session that can't be shown to exist.
fn alive(conn: &Locked<'_>, who: &dyn Credential, now_ms: i64) -> bool {
    who.is_live(&Reader::new(conn), now_ms)
        .is_ok_and(|live| live)
}

/// `put_device_options` was given something other than a JSON object.
#[derive(Debug)]
pub enum HaOptionsError {
    NotAnObject,
    Store(StoreError),
}

/// The one login in progress: started (its first requests are on their way) or waiting for its code. It belongs to
/// the web session that started it (`session_hash`).
struct Pending {
    id: u64,
    session_hash: String,
    started_at_ms: i64,
    /// `None` while its requests are on their way.
    waiting: Option<Waiting>,
}

struct Waiting {
    url: String,
    username: String,
    flow_id: String,
}

/// How the connection task's write of a refreshed session went.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Stored {
    Written,
    /// The file still holds this session, but the write failed (the task carries on with the new token).
    Failed,
    /// The file no longer holds this session (logged out or replaced meanwhile): nothing written.
    NotOurs,
}

/// SEND TEST of the Speaker rest alarm plays a sound on a media player: at most one per 3 s, whoever asks.
pub const REST_ALARM_TEST_EVERY_MS: i64 = 3_000;

/// The server's Home Assistant side, shared by the routes (`AppState::ha`): the login, the session file and the
/// connection task's handle.
pub struct HaState {
    /// Where the session file lives; `None` (tests that never log in) refuses to save one.
    data_dir: Option<PathBuf>,
    /// The login from the server's settings. It is used while no web login is saved: a web login wins over it, and
    /// LOG OUT of that web login goes back to it.
    pub env_login: Option<HaEnvLogin>,
    /// Which addresses Home Assistant may be at (`address.rs`); `client` resolves names by it.
    addresses: AddressPolicy,
    pub client: reqwest::Client,
    pending: Mutex<Option<Pending>>,
    next_id: Mutex<u64>,
    /// Why the env login failed (an error code, or `two_factor`); `None` before it ran and after it worked.
    env_error: Mutex<Option<&'static str>>,
    /// The URL of the session file last found not allowed, so `session()` (read on every status) logs it once.
    refused_file_url: Mutex<Option<String>>,
    /// Every read-then-write and erase of the session file holds this: the writer uses one fixed temporary name,
    /// and the session a write replaces or an erase removes is the one whose refresh token gets revoked. Lock order:
    /// the store (when held) before this.
    file_lock: Mutex<()>,
    /// The connection task (`client::spawn` starts it); told after every write or erase of the session file.
    pub connection: HaHandle,
    /// The picker lists' cached `/api/states` and `/api/services`.
    pub options: options::OptionsCache,
    env_run: Mutex<EnvRun>,
    /// Rung by TRY AGAIN while the env login waits out its backoff.
    env_wake: tokio::sync::Notify,
    /// Held by the one TRY AGAIN at work; it holds when the last one started an attempt (`RETRY_EVERY`).
    retry_gate: tokio::sync::Mutex<Option<Instant>>,
    /// When the last rest alarm test was sent (the server clock's ms): at most one per `REST_ALARM_TEST_EVERY_MS`.
    rest_alarm_test_at_ms: Mutex<Option<i64>>,
    /// `WORKOUTD_PUBLIC_URL` (`Config::public_url`): where a media player fetches the rest alarm sound for the web's
    /// SEND TEST. `None`: SEND TEST answers `no_public_url`.
    pub public_url: Option<String>,
    /// The store: the web sessions are checked in it, and `ha_options` lives in it.
    db: Arc<Store>,
}

impl HaState {
    pub fn new(
        db: Arc<Store>,
        data_dir: Option<PathBuf>,
        env_login: Option<HaEnvLogin>,
    ) -> HaState {
        HaState {
            db,
            data_dir,
            env_login,
            addresses: AddressPolicy::default(),
            client: login::http_client(AddressPolicy::default()),
            pending: Mutex::new(None),
            next_id: Mutex::new(0),
            env_error: Mutex::new(None),
            refused_file_url: Mutex::new(None),
            file_lock: Mutex::new(()),
            connection: HaHandle::new(),
            options: options::OptionsCache::default(),
            env_run: Mutex::new(EnvRun {
                phase: EnvPhase::Idle,
                again: false,
            }),
            env_wake: tokio::sync::Notify::new(),
            retry_gate: tokio::sync::Mutex::new(None),
            rest_alarm_test_at_ms: Mutex::new(None),
            public_url: None,
        }
    }

    /// The board's Home Assistant options, stored whole (R36); anything but a JSON object is refused.
    pub fn put_device_options(&self, v: &Value, now_ms: i64) -> Result<(), HaOptionsError> {
        if !v.is_object() {
            return Err(HaOptionsError::NotAnObject);
        }
        self.put_options_body(&v.to_string(), now_ms, "device")
            .map_err(HaOptionsError::Store)
    }

    /// A body that differs from the stored one is a logged change; the same body again only moves its time.
    fn put_options_body(&self, body: &str, now_ms: i64, by: &str) -> Result<(), StoreError> {
        let mut conn = self.db.lock();
        if store::get(&conn)?.is_some_and(|(stored, _)| stored == body) {
            return conn.bookkeeping(|b| store::touch(b, now_ms));
        }
        conn.write(now_ms, |tx| {
            store::put_body(tx, body, now_ms)?;
            let change = Change {
                owner: Owner::HomeAssistant,
                kind: "options",
                by: by.to_string(),
                body: serde_json::json!({"body": body, "at_ms": now_ms}),
            };
            Ok::<_, StoreError>(((), vec![change]))
        })
    }

    /// Replays a `home_assistant` `options` entry (a restore): the body and its time.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> {
        let bad = |what: &str| StoreError::Internal(format!("change log entry {}: {what}", e.n));
        if e.kind != "options" {
            return Err(bad(&format!("unknown kind {}", e.kind)));
        }
        let body = e.body["body"].as_str().ok_or_else(|| bad("no body"))?;
        let at = e.body["at_ms"].as_i64().unwrap_or(e.at_ms);
        self.db
            .lock()
            .replay(e.n, |tx| store::put_body(tx, body, at))
    }

    /// The options the board sent last, and when; `None` before any.
    pub fn device_options(&self) -> Result<Option<(Value, i64)>, StoreError> {
        let Some((body, at)) = store::get(&self.db.lock())? else {
            return Ok(None);
        };
        // Never the body in a log: it names the home's devices.
        let options = serde_json::from_str::<Value>(&body)
            .map_err(|_| StoreError::Internal("ha-options body does not parse".into()))?;
        Ok(Some((options, at)))
    }

    /// `who` still live: a request checks this before and after it waits on Home Assistant.
    pub fn session_live(&self, who: &WebSession, now_ms: i64) -> Result<bool, StoreError> {
        who.is_live(&Reader::new(&self.db.lock()), now_ms)
    }

    /// The check the connection task runs just before it sends a call (a store error counts as ended).
    pub fn session_check(
        self: &Arc<Self>,
        who: &WebSession,
        clock: Arc<dyn Clock>,
    ) -> impl Fn() -> bool + Send + Sync + 'static {
        let (ha, who) = (self.clone(), who.clone());
        move || alive(&ha.db.lock(), &who, clock.now_ms())
    }

    /// This server's network address (`Config::public_url`), for the web's SEND TEST.
    pub fn with_public_url(mut self, public_url: Option<String>) -> HaState {
        self.public_url = public_url;
        self
    }

    /// A rest alarm test may go now (`now_ms`, the server clock): true, and it is noted; false within
    /// `REST_ALARM_TEST_EVERY_MS` of the last one.
    pub fn take_rest_alarm_test(&self, now_ms: i64) -> bool {
        let mut last = lock(&self.rest_alarm_test_at_ms);
        if last.is_some_and(|at| now_ms - at < REST_ALARM_TEST_EVERY_MS && now_ms >= at) {
            return false;
        }
        *last = Some(now_ms);
        true
    }

    /// A test taken at `taken_ms` that was never sent: its 3 s go back, so SEND TEST can ask again at once.
    pub fn release_rest_alarm_test(&self, taken_ms: i64) {
        let mut last = lock(&self.rest_alarm_test_at_ms);
        if *last == Some(taken_ms) {
            *last = None;
        }
    }

    /// Tests only: the fake Home Assistant listens on 127.0.0.1, so loopback is allowed (and nothing else of
    /// `address.rs`'s refused list). Only the test helpers call this; `main` doesn't, and no setting or env var leads
    /// here.
    #[doc(hidden)]
    pub fn allowing_loopback_for_tests(mut self) -> HaState {
        self.addresses = AddressPolicy::loopback_for_tests();
        self.client = login::http_client(self.addresses);
        self
    }

    /// Tests only: the env login as if it had failed with `code` (an `env_error` the fake can't bring about, such as
    /// `tls_untrusted`: it speaks plain HTTP). Only the test helpers call this.
    #[doc(hidden)]
    pub fn with_env_error_for_tests(self, code: &'static str) -> HaState {
        *lock(&self.env_error) = Some(code);
        self
    }

    /// Tests only: the env login's run is claimed or running (not `Idle`).
    #[doc(hidden)]
    pub fn env_login_running_for_tests(&self) -> bool {
        lock(&self.env_run).phase != EnvPhase::Idle
    }

    pub(crate) fn addresses(&self) -> AddressPolicy {
        self.addresses
    }

    /// Tells the connection task the session file changed (a login, a logout, the env login's erase).
    fn session_changed(&self) {
        self.connection.session_changed(self.session().is_some());
    }

    /// The connection task's refresh: writes `next` only while the file still holds that session (same URL and
    /// refresh token), so a logout or a new login that came meanwhile is never overwritten.
    pub fn store_refreshed(&self, next: &HaSessionFile) -> Stored {
        let Some(dir) = &self.data_dir else {
            return Stored::NotOurs;
        };
        let _file = lock(&self.file_lock);
        match session_file::read(dir) {
            Ok(Some(current))
                if current.url == next.url && current.refresh_token == next.refresh_token =>
            {
                match session_file::write(dir, next) {
                    Ok(()) => Stored::Written,
                    Err(e) => {
                        log::line(&format!("session file not written: {e}"));
                        Stored::Failed
                    }
                }
            }
            _ => Stored::NotOurs,
        }
    }

    /// The connection task's erase after `invalid_grant` / `access_denied`: only while the file still holds that
    /// refresh token. False when another session replaced it meanwhile.
    pub fn erase_revoked(&self, refresh_token: &Secret) -> bool {
        let Some(dir) = &self.data_dir else {
            return true;
        };
        let _file = lock(&self.file_lock);
        match session_file::read(dir) {
            Ok(Some(current)) if current.refresh_token != *refresh_token => false,
            _ => {
                if let Err(e) = session_file::erase(dir) {
                    log::line(&format!("session file not erased: {e}"));
                }
                true
            }
        }
    }

    /// The session file, if there is one. A file that can't be read counts as none (and is logged), and so does one
    /// whose URL isn't allowed (a literal address `address.rs` refuses, saved before that rule): nothing is ever sent
    /// there, and a new login replaces it.
    pub fn session(&self) -> Option<HaSessionFile> {
        let dir = self.data_dir.as_ref()?;
        let file = session_file::read(dir).unwrap_or_else(|e| {
            log::line(&format!("session file unreadable: {e}"));
            None
        })?;
        let allowed = self.allows_url(&file.url);
        let mut refused = lock(&self.refused_file_url);
        if allowed {
            *refused = None;
            return Some(file);
        }
        if refused.as_deref() != Some(file.url.as_str()) {
            log::line("session file not used: its address isn't allowed");
            *refused = Some(file.url);
        }
        None
    }

    /// A saved URL is still one the login would take: its literal address, if it has one, is allowed (a name is
    /// checked when it is resolved).
    fn allows_url(&self, url: &str) -> bool {
        normalize_ha_url_for(url, self.addresses).is_ok()
    }

    /// Which login is in use: the session file's maker (a file of the web app's, or any file without the env login,
    /// is the web login), else the env login when set.
    fn in_use(&self, session: Option<&HaSessionFile>) -> Option<MadeBy> {
        match (session, &self.env_login) {
            (Some(s), Some(_)) => Some(s.made_by),
            (Some(_), None) => Some(MadeBy::Web),
            (None, Some(_)) => Some(MadeBy::Env),
            (None, None) => None,
        }
    }

    /// A web login's session file is saved: the env login must neither run nor overwrite it. Read as it is, whatever
    /// its address (`session()` hides one no longer allowed, and the env login's tokens would only be revoked unsaved).
    fn web_login_saved(&self) -> bool {
        self.data_dir.as_ref().is_some_and(|dir| {
            session_file::read(dir).is_ok_and(|f| f.is_some_and(|s| s.made_by == MadeBy::Web))
        })
    }

    /// The env login was refused for a reason only the server's settings fix (not `RETRYABLE_ENV_ERRORS`): running it
    /// again would send a known-bad login toward an IP ban. A restart clears it (the settings only change then).
    fn env_refused_for_good(&self) -> bool {
        lock(&self.env_error).is_some_and(|code| !RETRYABLE_ENV_ERRORS.contains(&code))
    }

    /// `GET /api/v1/ha`. The status is the connection task's. An env URL that doesn't normalise shows as `null` (it
    /// may hold a login); `env_error` says why. `from_env`: the login in use is the env login; `env_login`: the
    /// server's settings hold one (LOG OUT of a web login goes back to it), `env_username` its user, `env_login_blocked`: it was refused for a reason only the
    /// settings fix, so it isn't run again until a restart. `env_error` only while the env login is
    /// the one in use.
    pub fn status(&self) -> Value {
        let session = self.session();
        let from_env = self.in_use(session.as_ref()) == Some(MadeBy::Env);
        let (url, username) = match (&session, &self.env_login) {
            (Some(s), _) => (Some(s.url.clone()), Some(s.username.clone())),
            (None, Some(e)) => (
                normalize_ha_url_for(&e.url, self.addresses).ok(),
                Some(e.username.clone()),
            ),
            (None, None) => (None, None),
        };
        json!({
            "status": self.connection.status().as_str(),
            "url": url,
            "username": username,
            "from_env": from_env,
            "env_login": self.env_login.is_some(),
            "env_username": self.env_login.as_ref().map(|e| e.username.clone()),
            // No detail, so it is shown also while a web login is in use: its LOG OUT won't log the env login in.
            "env_login_blocked": self.env_login.is_some() && self.env_refused_for_good(),
            "env_error": if from_env { *lock(&self.env_error) } else { None },
        })
    }

    /// `POST /api/v1/ha/login` from the web session `web`. Also with the env login set: a web login wins over it.
    pub async fn web_login(
        &self,
        web: &WebSession,
        url: &str,
        username: &str,
        password: &Secret,
        clock: &dyn Clock,
    ) -> Result<LoginResult, HaError> {
        normalize_ha_url_for(url, self.addresses)?;
        let id = self.claim(web, clock.now_ms())?;
        let begun = login::begin(
            &self.client,
            self.addresses,
            url,
            username,
            password,
            clock.now_ms(),
        )
        .await;
        let session = {
            let mut pending = lock(&self.pending);
            let ours = pending.as_ref().is_some_and(|p| p.id == id);
            match begun {
                Ok(Begun::TwoFactor { url, flow_id }) => {
                    if let (true, Some(p)) = (ours, pending.as_mut()) {
                        p.waiting = Some(Waiting {
                            url,
                            username: username.to_string(),
                            flow_id,
                        });
                    }
                    log::line("login: two-factor code asked");
                    return Ok(LoginResult::TwoFactor);
                }
                Ok(Begun::LoggedIn(session)) => {
                    if ours {
                        *pending = None;
                    }
                    session
                }
                Err(e) => {
                    if ours {
                        *pending = None;
                    }
                    log::line(&format!("login refused: {}", e.code()));
                    return Err(e);
                }
            }
        };
        self.save(session, MadeBy::Web, Some(web), clock).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `POST /api/v1/ha/login/code`: only the web session that started the login, within 5 min.
    pub async fn web_code(
        &self,
        web: &WebSession,
        code: &Secret,
        clock: &dyn Clock,
    ) -> Result<LoginResult, HaError> {
        let now = clock.now_ms();
        // The flow is taken out while its code is on the way, so a second code waits its turn as `login_running`.
        let (id, waiting) = {
            let mut pending = lock(&self.pending);
            match pending.as_mut() {
                Some(p)
                    if p.session_hash == web.session_hash()
                        && now - p.started_at_ms <= LOGIN_FLOW_MS =>
                {
                    match p.waiting.take() {
                        Some(w) => (p.id, w),
                        None => return Err(HaError::LoginRunning),
                    }
                }
                Some(p) if now - p.started_at_ms > LOGIN_FLOW_MS => {
                    *pending = None;
                    return Err(HaError::LoginExpired);
                }
                _ => return Err(HaError::LoginExpired),
            }
        };
        let sent = login::send_code(
            &self.client,
            &waiting.url,
            &waiting.username,
            &waiting.flow_id,
            code,
            now,
        )
        .await;
        let session = {
            let mut pending = lock(&self.pending);
            let ours = pending.as_ref().is_some_and(|p| p.id == id);
            match sent {
                // The flow is still open at Home Assistant: the code may be sent again.
                Err(e @ (HaError::WrongCode | HaError::HaUnreachable)) => {
                    if let (true, Some(p)) = (ours, pending.as_mut()) {
                        p.waiting = Some(waiting);
                    }
                    log::line(&format!(
                        "login: code not taken ({}), may try again",
                        e.code()
                    ));
                    return Err(e);
                }
                Err(e) => {
                    if ours {
                        *pending = None;
                    }
                    log::line(&format!("login refused: {}", e.code()));
                    return Err(e);
                }
                Ok(session) => {
                    if ours {
                        *pending = None;
                    }
                    session
                }
            }
        };
        self.save(session, MadeBy::Web, Some(web), clock).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `DELETE /api/v1/ha/session`: takes the session and erases the file in one step, then revokes exactly that
    /// refresh token at Home Assistant (best effort: a failure doesn't stop the logout, nor does a failed erase stop
    /// the revoke). With the env login set, only a web login's file is logged out of (`env_login` otherwise, checked
    /// in the same step), and the env login then runs again: the server goes back to it.
    pub async fn logout(
        self: &Arc<Self>,
        web: &WebSession,
        clock: Arc<dyn Clock>,
    ) -> Result<(), HaError> {
        let env = self.env_login.is_some();
        let (removed, erased) = {
            let conn = self.db.lock();
            if !alive(&conn, web, clock.now_ms()) {
                return Err(HaError::SessionEnded);
            }
            match &self.data_dir {
                None if env => return Err(HaError::EnvLogin),
                None => (None, Ok(())),
                Some(dir) => {
                    let _file = lock(&self.file_lock);
                    let removed = session_file::read(dir).ok().flatten();
                    if env && removed.as_ref().is_none_or(|s| s.made_by == MadeBy::Env) {
                        return Err(HaError::EnvLogin);
                    }
                    (removed, session_file::erase(dir))
                }
            }
        };
        self.session_changed();
        if env {
            log::line("logged out of the web login; back to the env login");
            self.run_env_login(clock);
        }
        if let Some(s) = removed {
            self.revoke_best_effort(&s, "logout").await;
        }
        erased.map_err(|e| {
            log::line(&format!("session file not erased: {e}"));
            HaError::EraseFailed
        })?;
        log::line("logged out");
        Ok(())
    }

    /// At server start: with the env login set, no web login saved and no session file of the same Home Assistant and
    /// user, the same login as the web login. An env login's file of another Home Assistant or user is erased first
    /// (its refresh token revoked), so a refused env login leaves `logged_out`. `ha_unreachable` is retried (1 s →
    /// 30 s); any other failure waits for a restart or TRY AGAIN. A web login saved meanwhile stops it, and is never
    /// overwritten (`save`).
    /// One at a time: a call while another runs does nothing (`run_env_login` asks the running one to run once more).
    /// TRY AGAIN (`retry`) cuts its backoff short, or runs it again after a refusal.
    pub async fn env_login_at_start(&self, clock: &dyn Clock) {
        if self.env_login.is_none() || !self.claim_env_run() {
            return;
        }
        self.env_login_claimed(clock).await;
    }

    /// Takes the env login's one run (`Idle` → `Trying`); false while another has it.
    fn claim_env_run(&self) -> bool {
        let mut run = lock(&self.env_run);
        if run.phase != EnvPhase::Idle {
            return false;
        }
        run.phase = EnvPhase::Trying;
        run.again = false;
        true
    }

    /// The env login's run, its claim taken (`claim_env_run`): it gives the claim back when it ends.
    async fn env_login_claimed(&self, clock: &dyn Clock) {
        let mut idle = EnvIdleOnDrop {
            run: &self.env_run,
            armed: true,
        };
        let Some(env) = &self.env_login else { return };
        loop {
            self.env_login_once(env, clock).await;
            self.connection.attempt_done();
            let mut run = lock(&self.env_run);
            // Asked again meanwhile, but just refused for a reason the settings must fix: not sent again.
            if run.again && self.env_refused_for_good() {
                log::line(
                    "env login: not run again; its refusal needs the server's settings changed",
                );
                run.again = false;
            }
            if !run.again {
                // In the same step as the check, so a `run_env_login` that saw it running is never lost.
                run.phase = EnvPhase::Idle;
                idle.armed = false;
                return;
            }
            run.again = false;
            run.phase = EnvPhase::Trying;
            drop(run);
            log::line("env login: runs again (the web login ended meanwhile)");
        }
    }

    /// Goes back to the env login (LOG OUT of a web login, or a web login revoked): runs it in the background, or,
    /// while it runs, has it run once more when it ends (its waiting cut short).
    /// Not after a refusal the server's settings must fix (`env_refused_for_good`): that login is never sent again
    /// until a restart. The run is claimed before it is spawned, so two calls close together start one run.
    pub fn run_env_login(self: &Arc<Self>, clock: Arc<dyn Clock>) {
        if self.env_login.is_none() {
            return;
        }
        {
            let mut run = lock(&self.env_run);
            // Under the run's lock (env_run, then env_error, as the run's end): a run that just ended refused
            // wrote its refusal before it gave the run back, so it is seen here.
            if self.env_refused_for_good() {
                log::line(
                    "env login: not run again; its refusal needs the server's settings changed",
                );
                return;
            }
            if run.phase != EnvPhase::Idle {
                run.again = true;
                self.env_wake.notify_one();
                return;
            }
            run.phase = EnvPhase::Trying;
            run.again = false;
        }
        let ha = self.clone();
        tokio::spawn(async move { ha.env_login_claimed(&*clock).await });
    }

    /// One run of the env login, up to its end (logged in, refused, or a web login in use).
    async fn env_login_once(&self, env: &HaEnvLogin, clock: &dyn Clock) {
        let file = self.session();
        if startup_choice(file.as_ref(), Some(env)) != StartupChoice::LoginWithEnv {
            return;
        }
        if let (Some(old), Some(dir)) = (file, &self.data_dir) {
            // Only that file: a web login saved since is kept.
            let erased = {
                let _file = lock(&self.file_lock);
                match session_file::read(dir) {
                    Ok(Some(now)) if now.refresh_token == old.refresh_token => {
                        Some(session_file::erase(dir))
                    }
                    _ => None,
                }
            };
            let Some(erased) = erased else {
                log::line("env login: the session file changed meanwhile; not run");
                return;
            };
            self.session_changed();
            match erased {
                Ok(()) => log::line("env login: the session of another login erased"),
                Err(e) => log::line(&format!(
                    "env login: the session of another login not erased: {e}"
                )),
            }
            self.revoke_best_effort(&old, "env login").await;
        }
        let mut attempt = 0;
        loop {
            // This try answers any TRY AGAIN rung before it, and any `run_env_login` asked before it: a wake left
            // over would cut the next wait short.
            let _ = self.env_wake.notified().now_or_never();
            lock(&self.env_run).again = false;
            if self.web_login_saved() {
                log::line("env login: stopped; a web login is in use");
                *lock(&self.env_error) = None;
                return;
            }
            let begun = login::begin(
                &self.client,
                self.addresses,
                &env.url,
                &env.username,
                &env.password,
                clock.now_ms(),
            )
            .await;
            let failed = match begun {
                Ok(Begun::LoggedIn(session)) => {
                    match self.save(session, MadeBy::Env, None, clock).await {
                        Ok(Saved::Written) => None,
                        Ok(Saved::WebLoginKept) => {
                            log::line("env login: a web login came meanwhile; it is kept");
                            *lock(&self.env_error) = None;
                            return;
                        }
                        Err(e) => Some(e.code()),
                    }
                }
                Ok(Begun::TwoFactor { .. }) => Some("two_factor"),
                Err(HaError::HaUnreachable) => {
                    *lock(&self.env_error) = Some(HaError::HaUnreachable.code());
                    let delay = env_retry_delay(attempt);
                    log::line(&format!(
                        "env login: ha_unreachable, trying again in {} s",
                        delay.as_secs()
                    ));
                    lock(&self.env_run).phase = EnvPhase::Waiting;
                    self.connection.attempt_done();
                    tokio::select! {
                        _ = tokio::time::sleep(delay) => attempt = attempt.saturating_add(1),
                        _ = self.env_wake.notified() => {
                            log::line("env login: trying again now");
                            attempt = 0;
                        }
                    }
                    lock(&self.env_run).phase = EnvPhase::Trying;
                    continue;
                }
                Err(e) => Some(e.code()),
            };
            *lock(&self.env_error) = failed;
            match failed {
                None => log::line("env login: logged in"),
                Some(code) => log::line(&format!(
                    "env login failed: {code}; not tried again until a restart or TRY AGAIN"
                )),
            }
            return;
        }
    }

    /// `POST /api/v1/ha/retry` (TRY AGAIN): tries to reach Home Assistant now, its backoff reset. The env login runs
    /// at once (cutting its backoff short, or again after a refusal); with a session file, the connection task
    /// connects at once. At most one attempt starts per `RETRY_EVERY` (a second TRY AGAIN within it waits out the rest)
    /// and none while one is running; `alive` (the web session) is asked just before anything starts. Then waits for
    /// that attempt's end, up to `RETRY_WAIT`, so the page reads the status it left.
    pub async fn retry(self: &Arc<Self>, clock: Arc<dyn Clock>, alive: impl Fn() -> bool) -> Retry {
        let mut attempts = self.connection.attempts();
        let done = match self.retry_gate.try_lock() {
            // Another TRY AGAIN is at work: its attempt is the one to wait for.
            Err(_) => {
                attempts.borrow_and_update();
                Retry::Running
            }
            // Connected, or logged out with no env login: answered at once.
            Ok(_) if !self.anything_to_try() => return Retry::Nothing,
            Ok(mut last) => {
                if let Some(at) = *last {
                    tokio::time::sleep_until(at + RETRY_EVERY).await;
                }
                if !alive() {
                    return Retry::SessionEnded;
                }
                // Only now: an attempt that ended during the wait above is not the one this TRY AGAIN starts.
                attempts.borrow_and_update();
                let done = self.start_retry(clock);
                if done == Retry::Tried {
                    *last = Some(Instant::now());
                }
                done
            }
        };
        if done != Retry::Nothing {
            let _ = tokio::time::timeout(RETRY_WAIT, attempts.changed()).await;
        }
        done
    }

    /// What `start_retry` would find something to do for (read only; it decides again once its turn came).
    fn anything_to_try(&self) -> bool {
        if lock(&self.env_run).phase != EnvPhase::Idle {
            return true;
        }
        if self.session().is_some() {
            return matches!(
                self.connection.status(),
                client::HaStatus::Unreachable | client::HaStatus::Connecting
            );
        }
        self.env_failed_retryably()
    }

    /// The env login failed in a way that may pass by itself (`RETRYABLE_ENV_ERRORS`): TRY AGAIN runs it again. A
    /// wrong login, a two-factor request, a refused user, an unusable URL or an untrusted certificate need the
    /// server's settings changed: running it again would only send a known-bad login toward an IP ban.
    fn env_failed_retryably(&self) -> bool {
        self.env_login.is_some()
            && lock(&self.env_error).is_some_and(|code| RETRYABLE_ENV_ERRORS.contains(&code))
    }

    fn start_retry(self: &Arc<Self>, clock: Arc<dyn Clock>) -> Retry {
        let run = lock(&self.env_run);
        match run.phase {
            EnvPhase::Trying => return Retry::Running,
            EnvPhase::Waiting => {
                log::line("retry: asked from the web app");
                self.env_wake.notify_one();
                return Retry::Tried;
            }
            EnvPhase::Idle => {}
        }
        drop(run);
        if self.session().is_some() {
            return match self.connection.status() {
                client::HaStatus::Unreachable => {
                    log::line("retry: asked from the web app");
                    self.connection.retry_now();
                    Retry::Tried
                }
                client::HaStatus::Connecting => Retry::Running,
                client::HaStatus::Connected | client::HaStatus::LoggedOut => Retry::Nothing,
            };
        }
        if self.env_failed_retryably() {
            log::line("retry: asked from the web app; env login runs again");
            self.run_env_login(clock);
            return Retry::Tried;
        }
        Retry::Nothing
    }

    /// Takes the one login slot for a new login. The same web session replaces its own login; another session's
    /// login keeps the slot for 5 min, unless that session has ended.
    fn claim(&self, web: &WebSession, now: i64) -> Result<u64, HaError> {
        let mut pending = lock(&self.pending);
        if let Some(p) = pending.as_ref()
            && p.session_hash != web.session_hash()
            && now - p.started_at_ms <= LOGIN_FLOW_MS
            && alive(
                &self.db.lock(),
                &SessionHash::new(p.session_hash.clone()),
                now,
            )
        {
            return Err(HaError::LoginRunning);
        }
        let id = {
            let mut next = lock(&self.next_id);
            *next += 1;
            *next
        };
        *pending = Some(Pending {
            id,
            session_hash: web.session_hash().to_string(),
            started_at_ms: now,
            waiting: None,
        });
        Ok(id)
    }

    /// Writes the session file as `made_by`'s, in one step with the web session's check (when there is one). The
    /// session it replaces gets its refresh token revoked; when the write fails or the web session has ended, the
    /// fresh tokens are revoked instead, since nothing keeps them. The env login never replaces a web login's file
    /// (checked in the same step): its tokens are revoked and the web login kept (`WebLoginKept`).
    async fn save(
        &self,
        mut session: HaSessionFile,
        made_by: MadeBy,
        web: Option<&WebSession>,
        clock: &dyn Clock,
    ) -> Result<Saved, HaError> {
        session.made_by = made_by;
        let written = {
            let conn = web.map(|w| (w, self.db.lock()));
            if let Some((w, conn)) = &conn
                && !alive(conn, *w, clock.now_ms())
            {
                Err(HaError::SessionEnded)
            } else {
                match &self.data_dir {
                    None => {
                        log::line("session file not written: no data folder");
                        Err(HaError::SaveFailed)
                    }
                    Some(dir) => {
                        let _file = lock(&self.file_lock);
                        let previous = session_file::read(dir).ok().flatten();
                        if made_by == MadeBy::Env
                            && previous.as_ref().is_some_and(|p| p.made_by == MadeBy::Web)
                        {
                            Ok(None)
                        } else {
                            session_file::write(dir, &session)
                                .map(|()| Some(previous))
                                .map_err(|e| {
                                    log::line(&format!("session file not written: {e}"));
                                    HaError::SaveFailed
                                })
                        }
                    }
                }
            }
        };
        match written {
            Ok(None) => {
                self.revoke_best_effort(&session, "env login kept out")
                    .await;
                Ok(Saved::WebLoginKept)
            }
            Ok(Some(previous)) => {
                log::line(&format!("logged in as {}", session.username));
                if made_by == MadeBy::Web {
                    // A failure that may pass by itself is old news, and a run waiting out its backoff stops at once.
                    // A refusal the server's settings must fix is kept (hidden while the web login is in use), so the
                    // way back after LOG OUT never sends that login again (`run_env_login`).
                    let mut env_error = lock(&self.env_error);
                    if env_error.is_some_and(|code| RETRYABLE_ENV_ERRORS.contains(&code)) {
                        *env_error = None;
                    }
                    drop(env_error);
                    self.env_wake.notify_one();
                }
                self.session_changed();
                if let Some(old) = previous
                    && old.refresh_token != session.refresh_token
                {
                    self.revoke_best_effort(&old, "replaced login").await;
                }
                Ok(Saved::Written)
            }
            Err(e) => {
                if e == HaError::SessionEnded {
                    log::line("login dropped: the web session ended meanwhile");
                }
                self.revoke_best_effort(&session, "unsaved login").await;
                Err(e)
            }
        }
    }

    async fn revoke_best_effort(&self, session: &HaSessionFile, why: &str) {
        if !self.allows_url(&session.url) {
            log::line(&format!("{why}: not revoked: its address isn't allowed"));
            return;
        }
        match login::revoke(&self.client, &session.url, &session.refresh_token).await {
            Ok(()) => log::line(&format!("{why}: saved login revoked")),
            Err(e) => log::line(&format!("{why}: revoke failed ({})", e.code())),
        }
    }
}

/// Puts the env login back to `Idle` however it ends (a panic, a dropped future); a normal end does it itself, in
/// the same step as its last check, and disarms this.
struct EnvIdleOnDrop<'a> {
    run: &'a Mutex<EnvRun>,
    armed: bool,
}

impl Drop for EnvIdleOnDrop<'_> {
    fn drop(&mut self) {
        if self.armed {
            let mut run = lock(self.run);
            run.phase = EnvPhase::Idle;
            run.again = false;
        }
    }
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::slices::db::test_support;
    use serde_json::json;

    const T0: i64 = 1_798_106_400_000;

    fn logged_ha(name: &str) -> HaState {
        HaState::new(test_support::logged_store(name), None, None)
    }

    #[test]
    fn the_same_ha_options_log_nothing() {
        let ha = logged_ha("same");
        let v = json!({"entity": "light.gym"});
        ha.put_device_options(&v, T0).unwrap();
        let before = test_support::logged(&ha.db).len();
        ha.put_device_options(&v, T0 + 5).unwrap();
        assert_eq!(test_support::logged(&ha.db).len(), before);
        assert_eq!(ha.device_options().unwrap(), Some((v, T0 + 5)));
    }

    #[test]
    fn changed_ha_options_log_the_body() {
        let ha = logged_ha("changed");
        ha.put_device_options(&json!({"entity": "light.gym"}), T0)
            .unwrap();
        let v = json!({"entity": "light.hall"});
        ha.put_device_options(&v, T0 + 1).unwrap();
        let e = test_support::last_of(&ha.db, Owner::HomeAssistant, "options");
        assert_eq!(e.body["body"], v.to_string());
        assert_eq!(e.body["at_ms"], T0 + 1);
        let n = test_support::logged(&ha.db)
            .iter()
            .filter(|e| e.owner == Owner::HomeAssistant)
            .count();
        assert_eq!(n, 2);
    }

    #[test]
    fn replay_of_ha_options_stores_the_body() {
        let ha = HaState::new(Arc::new(Store::enforcing_for_tests().unwrap()), None, None);
        let v = json!({"entity": "light.gym"});
        let e = LoggedChange {
            n: 2,
            at_ms: T0,
            by: "device".into(),
            owner: Owner::HomeAssistant,
            kind: "options".into(),
            body: json!({"body": v.to_string(), "at_ms": T0}),
        };
        ha.replay(&e).unwrap();
        assert_eq!(ha.device_options().unwrap(), Some((v, T0)));
    }
}
