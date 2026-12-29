//! The server's own Home Assistant login, for the web app only (GLOSSARY "Web Home Assistant login"; plan 6e).

pub mod actions;
pub mod address;
pub mod client;
pub mod entities;
pub mod live;
pub mod log;
pub mod login;
pub mod options;
pub mod rest;
pub mod secret;
pub mod session_file;
pub mod url;
pub mod ws;

use crate::clock::Clock;
use crate::store::Store;
use address::AddressPolicy;
use client::HaHandle;
use futures_util::FutureExt;
use login::{Begun, HaError, LoginResult};
use rusqlite::Connection;
use secret::Secret;
use serde_json::{Value, json};
use session_file::HaSessionFile;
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

/// The session file is used unless the env login names another Home Assistant or user.
pub fn startup_choice(file: Option<&HaSessionFile>, env: Option<&HaEnvLogin>) -> StartupChoice {
    match (file, env) {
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

/// The web session a request came with: checked again after Home Assistant answered, under the store lock in the
/// same step as the session file's write or erase, so a session that ended meanwhile leaves no login behind.
pub struct WebSession<'a> {
    pub store: &'a Store,
    pub hash: &'a str,
}

impl WebSession<'_> {
    fn alive_in(&self, conn: &Connection, now_ms: i64) -> bool {
        is_alive(conn, self.hash, now_ms)
    }
}

/// A store error counts as ended: nothing is saved for a session that can't be shown to exist.
fn is_alive(conn: &Connection, hash: &str, now_ms: i64) -> bool {
    crate::store::accounts::session_account(conn, hash, now_ms).is_ok_and(|found| found.is_some())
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
    /// The login from the server's settings; while set, the web app can neither log in nor out.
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
    env_phase: Mutex<EnvPhase>,
    /// Rung by TRY AGAIN while the env login waits out its backoff.
    env_wake: tokio::sync::Notify,
    /// Held by the one TRY AGAIN at work; it holds when the last one started an attempt (`RETRY_EVERY`).
    retry_gate: tokio::sync::Mutex<Option<Instant>>,
    /// When the last rest alarm test was sent (the server clock's ms): at most one per `REST_ALARM_TEST_EVERY_MS`.
    rest_alarm_test_at_ms: Mutex<Option<i64>>,
    /// `WORKOUTD_PUBLIC_URL` (`Config::public_url`): where a media player fetches the rest alarm sound for the web's
    /// SEND TEST. `None`: SEND TEST answers `no_public_url`.
    pub public_url: Option<String>,
}

impl HaState {
    pub fn new(data_dir: Option<PathBuf>, env_login: Option<HaEnvLogin>) -> HaState {
        HaState {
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
            env_phase: Mutex::new(EnvPhase::Idle),
            env_wake: tokio::sync::Notify::new(),
            retry_gate: tokio::sync::Mutex::new(None),
            rest_alarm_test_at_ms: Mutex::new(None),
            public_url: None,
        }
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

    /// A test taken at `taken_ms` that Home Assistant didn't run: its 3 s go back, so TRY AGAIN can ask at once.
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

    /// `GET /api/v1/ha`. The status is the connection task's. An env URL that doesn't normalise shows as `null` (it
    /// may hold a login); `env_error` says why.
    pub fn status(&self) -> Value {
        let session = self.session();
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
            "from_env": self.env_login.is_some(),
            "env_error": *lock(&self.env_error),
        })
    }

    /// `POST /api/v1/ha/login` from the web session `web`.
    pub async fn web_login(
        &self,
        web: &WebSession<'_>,
        url: &str,
        username: &str,
        password: &Secret,
        clock: &dyn Clock,
    ) -> Result<LoginResult, HaError> {
        if self.env_login.is_some() {
            return Err(HaError::EnvLogin);
        }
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
        self.save(session, Some(web), clock).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `POST /api/v1/ha/login/code`: only the web session that started the login, within 5 min.
    pub async fn web_code(
        &self,
        web: &WebSession<'_>,
        code: &Secret,
        clock: &dyn Clock,
    ) -> Result<LoginResult, HaError> {
        if self.env_login.is_some() {
            return Err(HaError::EnvLogin);
        }
        let now = clock.now_ms();
        // The flow is taken out while its code is on the way, so a second code waits its turn as `login_running`.
        let (id, waiting) = {
            let mut pending = lock(&self.pending);
            match pending.as_mut() {
                Some(p) if p.session_hash == web.hash && now - p.started_at_ms <= LOGIN_FLOW_MS => {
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
        self.save(session, Some(web), clock).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `DELETE /api/v1/ha/session`: takes the session and erases the file in one step, then revokes exactly that
    /// refresh token at Home Assistant (best effort: a failure doesn't stop the logout, nor does a failed erase stop
    /// the revoke).
    pub async fn logout(&self, web: &WebSession<'_>, clock: &dyn Clock) -> Result<(), HaError> {
        if self.env_login.is_some() {
            return Err(HaError::EnvLogin);
        }
        let (removed, erased) = {
            let conn = web.store.lock();
            if !web.alive_in(&conn, clock.now_ms()) {
                return Err(HaError::SessionEnded);
            }
            match &self.data_dir {
                None => (None, Ok(())),
                Some(dir) => {
                    let _file = lock(&self.file_lock);
                    let removed = session_file::read(dir).ok().flatten();
                    (removed, session_file::erase(dir))
                }
            }
        };
        self.session_changed();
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

    /// At server start: with the env login set and no session file of the same Home Assistant and user, the same
    /// login as the web login. A file of another Home Assistant or user is erased first (its refresh token revoked),
    /// so a refused env login leaves `logged_out`. `ha_unreachable` is retried (1 s → 30 s); any other failure waits
    /// for a restart or TRY AGAIN.
    /// One at a time: a call while another runs does nothing. TRY AGAIN (`retry`) cuts its backoff short, or runs it
    /// again after a refusal.
    pub async fn env_login_at_start(&self, clock: &dyn Clock) {
        let Some(env) = &self.env_login else { return };
        {
            let mut phase = lock(&self.env_phase);
            if *phase != EnvPhase::Idle {
                return;
            }
            *phase = EnvPhase::Trying;
        }
        let _idle = EnvIdleOnDrop(&self.env_phase);
        let file = self.session();
        if startup_choice(file.as_ref(), Some(env)) != StartupChoice::LoginWithEnv {
            self.connection.attempt_done();
            return;
        }
        if let (Some(old), Some(dir)) = (file, &self.data_dir) {
            let erased = {
                let _file = lock(&self.file_lock);
                session_file::erase(dir)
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
            // This try answers any TRY AGAIN rung before it: a wake left over would cut the next wait short.
            let _ = self.env_wake.notified().now_or_never();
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
                Ok(Begun::LoggedIn(session)) => match self.save(session, None, clock).await {
                    Ok(()) => None,
                    Err(e) => Some(e.code()),
                },
                Ok(Begun::TwoFactor { .. }) => Some("two_factor"),
                Err(HaError::HaUnreachable) => {
                    *lock(&self.env_error) = Some(HaError::HaUnreachable.code());
                    let delay = env_retry_delay(attempt);
                    log::line(&format!(
                        "env login: ha_unreachable, trying again in {} s",
                        delay.as_secs()
                    ));
                    *lock(&self.env_phase) = EnvPhase::Waiting;
                    self.connection.attempt_done();
                    tokio::select! {
                        _ = tokio::time::sleep(delay) => attempt = attempt.saturating_add(1),
                        _ = self.env_wake.notified() => {
                            log::line("env login: trying again now (TRY AGAIN)");
                            attempt = 0;
                        }
                    }
                    *lock(&self.env_phase) = EnvPhase::Trying;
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
            self.connection.attempt_done();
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
        if *lock(&self.env_phase) != EnvPhase::Idle {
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
        let phase = lock(&self.env_phase);
        match *phase {
            EnvPhase::Trying => return Retry::Running,
            EnvPhase::Waiting => {
                log::line("retry: asked from the web app");
                self.env_wake.notify_one();
                return Retry::Tried;
            }
            EnvPhase::Idle => {}
        }
        drop(phase);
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
            let ha = self.clone();
            tokio::spawn(async move { ha.env_login_at_start(&*clock).await });
            return Retry::Tried;
        }
        Retry::Nothing
    }

    /// Takes the one login slot for a new login. The same web session replaces its own login; another session's
    /// login keeps the slot for 5 min, unless that session has ended.
    fn claim(&self, web: &WebSession<'_>, now: i64) -> Result<u64, HaError> {
        let mut pending = lock(&self.pending);
        if let Some(p) = pending.as_ref()
            && p.session_hash != web.hash
            && now - p.started_at_ms <= LOGIN_FLOW_MS
            && is_alive(&web.store.lock(), &p.session_hash, now)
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
            session_hash: web.hash.to_string(),
            started_at_ms: now,
            waiting: None,
        });
        Ok(id)
    }

    /// Writes the session file, in one step with the web session's check (when there is one). The session it
    /// replaces gets its refresh token revoked; when the write fails or the web session has ended, the fresh tokens
    /// are revoked instead, since nothing keeps them.
    async fn save(
        &self,
        session: HaSessionFile,
        web: Option<&WebSession<'_>>,
        clock: &dyn Clock,
    ) -> Result<(), HaError> {
        let written = {
            let conn = web.map(|w| (w, w.store.lock()));
            if let Some((w, conn)) = &conn
                && !w.alive_in(conn, clock.now_ms())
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
                        session_file::write(dir, &session)
                            .map(|()| previous)
                            .map_err(|e| {
                                log::line(&format!("session file not written: {e}"));
                                HaError::SaveFailed
                            })
                    }
                }
            }
        };
        match written {
            Ok(previous) => {
                log::line(&format!("logged in as {}", session.username));
                self.session_changed();
                if let Some(old) = previous
                    && old.refresh_token != session.refresh_token
                {
                    self.revoke_best_effort(&old, "replaced login").await;
                }
                Ok(())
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

/// Puts the env login back to `Idle` however it ends.
struct EnvIdleOnDrop<'a>(&'a Mutex<EnvPhase>);

impl Drop for EnvIdleOnDrop<'_> {
    fn drop(&mut self) {
        *lock(self.0) = EnvPhase::Idle;
    }
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}
