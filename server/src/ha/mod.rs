//! The server's own Home Assistant login, for the web app only (GLOSSARY "Web Home Assistant login"; plan 6e).

pub mod log;
pub mod login;
pub mod secret;
pub mod session_file;
pub mod url;

use crate::clock::Clock;
use login::{Begun, HaError, LoginResult};
use secret::Secret;
use serde_json::{Value, json};
use session_file::HaSessionFile;
use std::path::PathBuf;
use std::sync::Mutex;
use std::time::Duration;
use url::normalize_ha_url;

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
                && normalize_ha_url(&e.url).is_ok_and(|url| url == f.url) =>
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

/// The server's Home Assistant side, shared by the routes (`AppState::ha`). Task 6e-3 adds the connection.
pub struct HaState {
    /// Where the session file lives; `None` (tests that never log in) refuses to save one.
    data_dir: Option<PathBuf>,
    /// The login from the server's settings; while set, the web app can neither log in nor out.
    pub env_login: Option<HaEnvLogin>,
    pub client: reqwest::Client,
    pending: Mutex<Option<Pending>>,
    next_id: Mutex<u64>,
    /// Why the env login failed (an error code, or `two_factor`); `None` before it ran and after it worked.
    env_error: Mutex<Option<&'static str>>,
    /// Every write and erase of the session file holds this: the writer uses one fixed temporary name.
    file_lock: Mutex<()>,
}

impl HaState {
    pub fn new(data_dir: Option<PathBuf>, env_login: Option<HaEnvLogin>) -> HaState {
        HaState {
            data_dir,
            env_login,
            client: login::http_client(),
            pending: Mutex::new(None),
            next_id: Mutex::new(0),
            env_error: Mutex::new(None),
            file_lock: Mutex::new(()),
        }
    }

    /// The session file, if there is one. A file that can't be read counts as none (and is logged).
    pub fn session(&self) -> Option<HaSessionFile> {
        let dir = self.data_dir.as_ref()?;
        session_file::read(dir).unwrap_or_else(|e| {
            log::line(&format!("session file unreadable: {e}"));
            None
        })
    }

    /// `GET /api/v1/ha`. Until the connection exists (Task 6e-3): `connecting` with a session file, else
    /// `logged_out`.
    pub fn status(&self) -> Value {
        let session = self.session();
        let (url, username) = match (&session, &self.env_login) {
            (Some(s), _) => (Some(s.url.clone()), Some(s.username.clone())),
            (None, Some(e)) => (
                Some(normalize_ha_url(&e.url).unwrap_or_else(|_| e.url.clone())),
                Some(e.username.clone()),
            ),
            (None, None) => (None, None),
        };
        json!({
            "status": if session.is_some() { "connecting" } else { "logged_out" },
            "url": url,
            "username": username,
            "from_env": self.env_login.is_some(),
            "env_error": *lock(&self.env_error),
        })
    }

    /// `POST /api/v1/ha/login` from the web session `session_hash`.
    pub async fn web_login(
        &self,
        session_hash: &str,
        url: &str,
        username: &str,
        password: &Secret,
        clock: &dyn Clock,
    ) -> Result<LoginResult, HaError> {
        if self.env_login.is_some() {
            return Err(HaError::EnvLogin);
        }
        normalize_ha_url(url).map_err(|_| HaError::BadUrl)?;
        let id = self.claim(session_hash, clock.now_ms())?;
        let begun = login::begin(&self.client, url, username, password, clock.now_ms()).await;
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
        self.save(session).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `POST /api/v1/ha/login/code`: only the web session that started the login, within 5 min.
    pub async fn web_code(
        &self,
        session_hash: &str,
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
                Some(p)
                    if p.session_hash == session_hash && now - p.started_at_ms <= LOGIN_FLOW_MS =>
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
                Err(HaError::WrongCode) => {
                    if let (true, Some(p)) = (ours, pending.as_mut()) {
                        p.waiting = Some(waiting);
                    }
                    log::line("login: wrong code");
                    return Err(HaError::WrongCode);
                }
                done => {
                    if ours {
                        *pending = None;
                    }
                    done.map_err(|e| {
                        log::line(&format!("login refused: {}", e.code()));
                        e
                    })?
                }
            }
        };
        self.save(session).await?;
        Ok(LoginResult::LoggedIn)
    }

    /// `DELETE /api/v1/ha/session`: revokes the refresh token at Home Assistant (a failure doesn't stop the logout),
    /// then erases the file.
    pub async fn logout(&self) -> Result<(), HaError> {
        if self.env_login.is_some() {
            return Err(HaError::EnvLogin);
        }
        if let Some(s) = self.session() {
            match login::revoke(&self.client, &s.url, &s.refresh_token).await {
                Ok(()) => log::line("logout: refresh token revoked"),
                Err(e) => log::line(&format!(
                    "logout: revoke failed ({}), logging out anyway",
                    e.code()
                )),
            }
        }
        self.erase()?;
        log::line("logged out");
        Ok(())
    }

    /// At server start: with the env login set and no session file of the same Home Assistant and user, the same
    /// login as the web login. `ha_unreachable` is retried (1 s → 30 s); any other failure waits for a restart.
    pub async fn env_login_at_start(&self, clock: &dyn Clock) {
        let Some(env) = &self.env_login else { return };
        if startup_choice(self.session().as_ref(), Some(env)) != StartupChoice::LoginWithEnv {
            return;
        }
        let mut attempt = 0;
        loop {
            let begun = login::begin(
                &self.client,
                &env.url,
                &env.username,
                &env.password,
                clock.now_ms(),
            )
            .await;
            let failed = match begun {
                Ok(Begun::LoggedIn(session)) => match self.save(session).await {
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
                    tokio::time::sleep(delay).await;
                    attempt = attempt.saturating_add(1);
                    continue;
                }
                Err(e) => Some(e.code()),
            };
            *lock(&self.env_error) = failed;
            match failed {
                None => log::line("env login: logged in"),
                Some(code) => log::line(&format!(
                    "env login failed: {code}; not tried again until a restart"
                )),
            }
            return;
        }
    }

    /// Takes the one login slot for a new login; a login started less than 5 min ago keeps it.
    fn claim(&self, session_hash: &str, now: i64) -> Result<u64, HaError> {
        let mut pending = lock(&self.pending);
        if pending
            .as_ref()
            .is_some_and(|p| now - p.started_at_ms <= LOGIN_FLOW_MS)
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
            session_hash: session_hash.to_string(),
            started_at_ms: now,
            waiting: None,
        });
        Ok(id)
    }

    /// Writes the session file; when that fails the fresh tokens are revoked, since nothing keeps them.
    async fn save(&self, session: HaSessionFile) -> Result<(), HaError> {
        let written = match &self.data_dir {
            None => Err("no data folder".to_string()),
            Some(dir) => {
                let _guard = lock(&self.file_lock);
                session_file::write(dir, &session).map_err(|e| e.to_string())
            }
        };
        match written {
            Ok(()) => {
                log::line(&format!("logged in as {}", session.username));
                Ok(())
            }
            Err(e) => {
                log::line(&format!("session file not written: {e}"));
                let _ = login::revoke(&self.client, &session.url, &session.refresh_token).await;
                Err(HaError::SaveFailed)
            }
        }
    }

    fn erase(&self) -> Result<(), HaError> {
        let Some(dir) = &self.data_dir else {
            return Ok(());
        };
        let _guard = lock(&self.file_lock);
        session_file::erase(dir).map_err(|e| {
            log::line(&format!("session file not erased: {e}"));
            HaError::EraseFailed
        })
    }
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}
