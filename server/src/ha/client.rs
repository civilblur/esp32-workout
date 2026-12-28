//! The connection to Home Assistant for the web app (plan 6e, Task 6e-3): one tokio task owns the WebSocket and the
//! session, by NERV OS's `HaService` rules (ported, not copied). Callers talk to it through `HaHandle` (an mpsc), so
//! one refresh at a time holds by construction.
//!
//! - Auth with the access token in the `auth` message (never in a URL), then `subscribe_entities` with only the
//!   watched media player: the `ha_settings` record's `media_player.entity_id`, re-read on every store change.
//! - Refresh 60 s before expiry, before a connect with a stale token, on a REST 401 (one refresh, then one retry) and
//!   after the first `auth_invalid`. A refresh answered `invalid_grant` or `access_denied` erases the session file
//!   (logged out; with the env login set, that login runs once more); any other failure, a proxy's HTML 403 included,
//!   keeps it and is tried again after the backoff.
//! - Backoff 1 s, doubling, capped at 30 s, reset by a successful connect. A ping every 30 s; no pong within 10 s
//!   drops the socket.
//! - Every log line goes through `ha::log`, without a token or a URL.

use crate::clock::Clock;
use crate::ha::entities::EntityTable;
use crate::ha::login::{self, REQUEST_TIMEOUT, RefreshError};
use crate::ha::session_file::HaSessionFile;
use crate::ha::ws::{self, Incoming};
use crate::ha::{HaState, Stored, env_retry_delay, log};
use crate::store::Store;
use futures_util::{SinkExt, StreamExt};
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::net::TcpStream;
use tokio::sync::{Notify, broadcast, mpsc, oneshot, watch};
use tokio::time::{Instant, sleep_until, timeout};
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::tungstenite::protocol::WebSocketConfig;
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream};

/// The refresh goes this long before the access token expires.
pub const REFRESH_MARGIN_MS: i64 = 60_000;
const MAX_REFRESH_WAIT_MS: i64 = 24 * 60 * 60 * 1000;
pub const PING_EVERY: Duration = Duration::from_secs(30);
pub const PONG_WITHIN: Duration = Duration::from_secs(10);
/// Room for a burst of state changes to a slow reader (the changes channel); a reader that falls further behind
/// gets `Lagged` and the newest state on the next change.
pub const EVENTS_CAPACITY: usize = 64;
const COMMANDS_CAPACITY: usize = 32;
/// One subscription's message: a media player's state is a few KB.
const MAX_MESSAGE_BYTES: usize = 1 << 20;

/// Where the connection stands (GLOSSARY "Home Assistant status").
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum HaStatus {
    LoggedOut,
    Connecting,
    Connected,
    Unreachable,
}

impl HaStatus {
    pub fn as_str(self) -> &'static str {
        match self {
            HaStatus::LoggedOut => "logged_out",
            HaStatus::Connecting => "connecting",
            HaStatus::Connected => "connected",
            HaStatus::Unreachable => "unreachable",
        }
    }
}

/// What the task tells its subscribers: every status change, and every real change of the watched entity's trimmed
/// state (the first state of each subscription included).
#[derive(Debug, Clone, PartialEq)]
pub enum HaEvent {
    Status(HaStatus),
    State {
        entity_id: String,
        state: String,
        attributes: Value,
    },
}

/// A service call: `POST /api/services/<domain>/<service>` with `{"entity_id", ...data}`.
#[derive(Debug, Clone, PartialEq)]
pub struct ServiceCall {
    pub domain: String,
    pub service: String,
    pub entity_id: String,
    /// An object (or null) merged after `entity_id`.
    pub data: Value,
}

/// One entry of `GET /api/states`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct EntityStateJson {
    pub entity_id: String,
    pub state: String,
    #[serde(default)]
    pub attributes: Value,
}

/// Why a call or a fetch failed. Never carries a reply body (it could hold a secret).
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum HaCallError {
    LoggedOut,
    /// No connection to Home Assistant (refused, reset, DNS, TLS, a 502–504 proxy, a refresh that failed).
    Unreachable,
    /// Home Assistant answered with this status (or `status` 0: the call was refused before it was sent, such as a
    /// name that isn't a Home Assistant domain or service). `reason` is the status' own name.
    Refused {
        status: u16,
        reason: String,
    },
    /// No answer within 10 s.
    Timeout,
}

enum Command {
    Call(ServiceCall, oneshot::Sender<Result<(), HaCallError>>),
    FetchStates(oneshot::Sender<Result<Vec<EntityStateJson>, HaCallError>>),
}

/// The status and the session generation it belongs to: every session change (login, logout, env login) bumps the
/// generation, so a status the task sets for a session that has since ended is dropped.
struct StatusSlot {
    status: HaStatus,
    generation: u64,
}

struct Shared {
    slot: Mutex<StatusSlot>,
    events: broadcast::Sender<HaEvent>,
    commands: mpsc::Sender<Command>,
    /// The task's end of `commands`, until the task starts.
    waiting: Mutex<Option<mpsc::Receiver<Command>>>,
    running: AtomicBool,
    /// Rung after the session file was written or erased by a login, a logout or the env login.
    session_changed: Notify,
}

/// The way in to the connection task. Cheap to clone; `AppState::ha_client` holds one.
#[derive(Clone)]
pub struct HaHandle {
    shared: Arc<Shared>,
}

impl Default for HaHandle {
    fn default() -> Self {
        HaHandle::new()
    }
}

impl HaHandle {
    /// A handle whose task hasn't started (`spawn` starts it): logged out until then.
    pub fn new() -> HaHandle {
        let (commands, waiting) = mpsc::channel(COMMANDS_CAPACITY);
        HaHandle {
            shared: Arc::new(Shared {
                slot: Mutex::new(StatusSlot {
                    status: HaStatus::LoggedOut,
                    generation: 0,
                }),
                events: broadcast::channel(EVENTS_CAPACITY).0,
                commands,
                waiting: Mutex::new(Some(waiting)),
                running: AtomicBool::new(false),
                session_changed: Notify::new(),
            }),
        }
    }

    pub fn status(&self) -> HaStatus {
        lock(&self.shared.slot).status
    }

    pub fn subscribe(&self) -> broadcast::Receiver<HaEvent> {
        self.shared.events.subscribe()
    }

    pub async fn call(&self, call: ServiceCall) -> Result<(), HaCallError> {
        self.ask(|reply| Command::Call(call, reply)).await
    }

    pub async fn fetch_states(&self) -> Result<Vec<EntityStateJson>, HaCallError> {
        self.ask(Command::FetchStates).await
    }

    async fn ask<T>(
        &self,
        command: impl FnOnce(oneshot::Sender<Result<T, HaCallError>>) -> Command,
    ) -> Result<T, HaCallError> {
        if self.status() == HaStatus::LoggedOut {
            return Err(HaCallError::LoggedOut);
        }
        if !self.shared.running.load(Ordering::SeqCst) {
            return Err(HaCallError::Unreachable);
        }
        let (reply, answer) = oneshot::channel();
        self.shared
            .commands
            .send(command(reply))
            .await
            .map_err(|_| HaCallError::Unreachable)?;
        answer.await.unwrap_or(Err(HaCallError::Unreachable))
    }

    /// The session file was written (`has_session`) or erased: the status says so at once (`connecting` or
    /// `logged_out`), and the task re-reads the file.
    pub(crate) fn session_changed(&self, has_session: bool) {
        self.reset(has_session);
        self.shared.session_changed.notify_one();
    }

    fn reset(&self, has_session: bool) {
        let mut slot = lock(&self.shared.slot);
        slot.generation += 1;
        let status = if has_session {
            HaStatus::Connecting
        } else {
            HaStatus::LoggedOut
        };
        self.put(&mut slot, status);
    }

    fn generation(&self) -> u64 {
        lock(&self.shared.slot).generation
    }

    /// Sets the status for the session of `generation`; dropped when the session has changed since.
    fn set_for(&self, generation: u64, status: HaStatus) {
        let mut slot = lock(&self.shared.slot);
        if slot.generation == generation {
            self.put(&mut slot, status);
        }
    }

    /// Under the slot's lock, so the events go out in the order the statuses were set.
    fn put(&self, slot: &mut StatusSlot, status: HaStatus) {
        if slot.status != status {
            slot.status = status;
            let _ = self.shared.events.send(HaEvent::Status(status));
        }
    }

    fn send_state(&self, entity_id: String, state: String, attributes: Value) {
        let _ = self.shared.events.send(HaEvent::State {
            entity_id,
            state,
            attributes,
        });
    }
}

/// Starts the connection task of `ha` (once; a second call does nothing). It connects at once when there is a session
/// file, and otherwise waits for a login.
pub fn spawn(ha: Arc<HaState>, store: Arc<Store>, clock: Arc<dyn Clock>) {
    let handle = ha.connection.clone();
    let Some(commands) = lock(&handle.shared.waiting).take() else {
        return;
    };
    handle.shared.running.store(true, Ordering::SeqCst);
    // The status is right before the first request reaches the server.
    handle.reset(ha.session().is_some());
    let store_changes = store.subscribe_changes();
    let task = Task {
        generation: handle.generation(),
        ha,
        store,
        clock,
        handle,
        commands,
        store_changes,
        session: None,
        refresh_at: None,
        attempt: 0,
        auth_refreshed: false,
        needs_refresh: false,
    };
    tokio::spawn(task.run());
}

type Socket = WebSocketStream<MaybeTlsStream<TcpStream>>;

/// How a connection ended.
enum Next {
    /// Dropped or failed: wait out the backoff, then connect again.
    Backoff,
    /// The session changed (logged out, replaced): start over with the file as it is now.
    Reload,
}

/// How a refresh went.
enum Refreshed {
    Ok,
    /// The session is gone (revoked, logged out, replaced).
    Gone,
    /// Not refreshed; the session is kept and the refresh tried again after the backoff.
    Failed,
}

enum OpenError {
    Unreachable,
    AuthInvalid,
}

struct Task {
    ha: Arc<HaState>,
    store: Arc<Store>,
    clock: Arc<dyn Clock>,
    handle: HaHandle,
    commands: mpsc::Receiver<Command>,
    store_changes: watch::Receiver<i64>,
    /// The session generation the task last read the file at.
    generation: u64,
    session: Option<HaSessionFile>,
    /// When the next refresh is due (scheduled from `expires_at_ms` by `AppState.clock`), or its retry.
    refresh_at: Option<Instant>,
    /// Backoff steps taken since the last successful connect.
    attempt: u32,
    /// An `auth_invalid` was answered with a refresh; the next one only backs off.
    auth_refreshed: bool,
    /// A refresh failed (not revoked): the next connect refreshes first.
    needs_refresh: bool,
}

impl Task {
    async fn run(mut self) {
        self.reload();
        loop {
            if self.session.is_none() {
                self.set_status(HaStatus::LoggedOut);
                self.wait(None).await;
                continue;
            }
            match self.connect_and_serve().await {
                Next::Reload => {}
                Next::Backoff => {
                    self.set_status(HaStatus::Unreachable);
                    let delay = env_retry_delay(self.attempt);
                    self.attempt = self.attempt.saturating_add(1);
                    log::line(&format!("connecting again in {} s", delay.as_secs()));
                    self.wait(Some(delay)).await;
                }
            }
        }
    }

    fn set_status(&self, status: HaStatus) {
        self.handle.set_for(self.generation, status);
    }

    /// Reads the session file again (after a login, a logout or the env login). True when the session is another
    /// one than the task held: the backoff and the refresh state start over.
    fn reload(&mut self) -> bool {
        self.generation = self.handle.generation();
        let next = self.ha.session();
        let same = match (&self.session, &next) {
            (Some(a), Some(b)) => a.url == b.url && a.refresh_token == b.refresh_token,
            (None, None) => true,
            _ => false,
        };
        if !same {
            self.attempt = 0;
            self.auth_refreshed = false;
            self.needs_refresh = false;
            self.set_session(next);
        }
        !same
    }

    fn set_session(&mut self, session: Option<HaSessionFile>) {
        self.refresh_at = session.as_ref().map(|s| {
            let wait_ms = s.expires_at_ms - REFRESH_MARGIN_MS - self.clock.now_ms();
            // Clamped: a file's expiry far in the future can't overflow the timer (a day is far above Home
            // Assistant's 30 min).
            Instant::now() + Duration::from_millis(wait_ms.clamp(0, MAX_REFRESH_WAIT_MS) as u64)
        });
        self.session = session;
    }

    fn is_stale(&self) -> bool {
        self.session
            .as_ref()
            .is_some_and(|s| self.clock.now_ms() >= s.expires_at_ms - REFRESH_MARGIN_MS)
    }

    /// Waits `delay` (or until the session changes, when `None`), answering calls meanwhile. Returns early when the
    /// session changed or ended.
    async fn wait(&mut self, delay: Option<Duration>) {
        let deadline = delay.map(|d| Instant::now() + d);
        let shared = self.handle.shared.clone();
        loop {
            tokio::select! {
                biased;
                _ = shared.session_changed.notified() => {
                    if self.reload() {
                        return;
                    }
                }
                Some(command) = self.commands.recv() => {
                    let before = self.session.is_some();
                    self.serve(command).await;
                    if before && self.session.is_none() {
                        return;
                    }
                }
                _ = sleep_until(deadline.unwrap_or_else(Instant::now)), if deadline.is_some() => return,
            }
        }
    }

    async fn connect_and_serve(&mut self) -> Next {
        if self.needs_refresh || self.is_stale() {
            match self.refresh().await {
                Refreshed::Ok => {}
                Refreshed::Gone => return Next::Reload,
                Refreshed::Failed => return Next::Backoff,
            }
        }
        let Some(session) = self.session.clone() else {
            return Next::Reload;
        };
        self.set_status(HaStatus::Connecting);
        let socket = match open(&session).await {
            Ok(socket) => socket,
            Err(OpenError::Unreachable) => return Next::Backoff,
            Err(OpenError::AuthInvalid) => {
                if self.auth_refreshed {
                    log::line("socket auth invalid again; trying again after the backoff");
                    return Next::Backoff;
                }
                log::line("socket auth invalid; refreshing the token");
                self.auth_refreshed = true;
                return match self.refresh().await {
                    Refreshed::Gone => Next::Reload,
                    Refreshed::Ok | Refreshed::Failed => Next::Backoff,
                };
            }
        };
        self.attempt = 0;
        self.auth_refreshed = false;
        self.set_status(HaStatus::Connected);
        log::line("connected");
        let mut live = Live::new(socket);
        let next = self.serve_socket(&mut live).await;
        live.close().await;
        next
    }

    async fn serve_socket(&mut self, live: &mut Live) -> Next {
        self.store_changes.borrow_and_update();
        if live.watch(self.watched()).await.is_err() {
            log::line("socket dropped");
            return Next::Backoff;
        }
        let shared = self.handle.shared.clone();
        loop {
            let refresh_at = self
                .refresh_at
                .unwrap_or_else(|| Instant::now() + PING_EVERY);
            let pong_by = live.pong.map(|(_, by)| by);
            tokio::select! {
                biased;
                message = live.socket.next() => match message {
                    Some(Ok(Message::Text(text))) => match ws::parse(text.as_str()) {
                        Some(Incoming::Event { id, event }) if Some(id) == live.subscription => {
                            for s in live.table.apply(&event) {
                                self.handle.send_state(s.entity_id, s.state, s.attributes);
                            }
                        }
                        Some(Incoming::Pong { id }) if live.pong.is_some_and(|(p, _)| p == id) => {
                            live.pong = None;
                        }
                        Some(Incoming::Result { id, success: false }) if Some(id) == live.subscription => {
                            log::line("subscription refused");
                        }
                        _ => {}
                    },
                    Some(Ok(Message::Close(_))) | Some(Err(_)) | None => {
                        log::line("socket dropped");
                        return Next::Backoff;
                    }
                    Some(Ok(_)) => {}
                },
                _ = shared.session_changed.notified() => {
                    if self.reload() {
                        log::line("session changed; socket closed");
                        return Next::Reload;
                    }
                }
                Some(command) = self.commands.recv() => {
                    self.serve(command).await;
                    if self.session.is_none() {
                        return Next::Reload;
                    }
                }
                Ok(()) = self.store_changes.changed() => {
                    let watched = self.watched();
                    if watched != live.watched && live.watch(watched).await.is_err() {
                        log::line("socket dropped");
                        return Next::Backoff;
                    }
                }
                _ = sleep_until(pong_by.unwrap_or_else(Instant::now)), if pong_by.is_some() => {
                    log::line("no pong within 10 s; socket dropped");
                    return Next::Backoff;
                }
                _ = sleep_until(live.next_ping) => {
                    if live.ping().await.is_err() {
                        log::line("socket dropped");
                        return Next::Backoff;
                    }
                }
                _ = sleep_until(refresh_at), if self.refresh_at.is_some() => {
                    match self.refresh().await {
                        Refreshed::Ok => {}
                        Refreshed::Gone => return Next::Reload,
                        // The socket stays up; the refresh is tried again after the backoff.
                        Refreshed::Failed => {
                            let delay = env_retry_delay(self.attempt);
                            self.attempt = self.attempt.saturating_add(1);
                            self.refresh_at = Some(Instant::now() + delay);
                        }
                    }
                }
            }
        }
    }

    /// The watched media player: the `ha_settings` record's `media_player.entity_id`. No record, a hidden one, or no
    /// player: nothing.
    fn watched(&self) -> Option<String> {
        let id = crate::ids::seed_id("ha_settings", "main");
        let found = crate::store::records::get(&self.store.lock(), &id);
        let record = match found {
            Ok(Some(r)) if !r.record.hidden => r.record,
            Ok(_) => return None,
            Err(e) => {
                log::line(&format!("settings not read: {e}"));
                return None;
            }
        };
        record.data["media_player"]["entity_id"]
            .as_str()
            .filter(|s| !s.is_empty())
            .map(String::from)
    }

    async fn serve(&mut self, command: Command) {
        match command {
            Command::Call(call, reply) => {
                let r = self.call(&call).await;
                let _ = reply.send(r);
            }
            Command::FetchStates(reply) => {
                let r = self.fetch_states().await;
                let _ = reply.send(r);
            }
        }
    }

    async fn call(&mut self, call: &ServiceCall) -> Result<(), HaCallError> {
        if !is_name(&call.domain) || !is_name(&call.service) {
            log::line("service call refused: not a service name");
            return Err(HaCallError::Refused {
                status: 0,
                reason: "not a service name".into(),
            });
        }
        let mut body = Map::new();
        body.insert("entity_id".into(), Value::String(call.entity_id.clone()));
        match &call.data {
            Value::Object(data) => {
                for (k, v) in data.iter().filter(|(k, _)| *k != "entity_id") {
                    body.insert(k.clone(), v.clone());
                }
            }
            Value::Null => {}
            _ => {
                return Err(HaCallError::Refused {
                    status: 0,
                    reason: "data is not an object".into(),
                });
            }
        }
        let path = format!("/api/services/{}/{}", call.domain, call.service);
        let body = Value::Object(body);
        let reply = self
            .rest(|client, url| client.post(format!("{url}{path}")).json(&body))
            .await?;
        if reply.status().is_success() {
            Ok(())
        } else {
            Err(refused(reply.status()))
        }
    }

    async fn fetch_states(&mut self) -> Result<Vec<EntityStateJson>, HaCallError> {
        let reply = self
            .rest(|client, url| client.get(format!("{url}/api/states")))
            .await?;
        let status = reply.status();
        if !status.is_success() {
            return Err(refused(status));
        }
        reply
            .json::<Vec<EntityStateJson>>()
            .await
            .map_err(|e| match call_error(e) {
                HaCallError::Timeout => HaCallError::Timeout,
                _ => HaCallError::Refused {
                    status: status.as_u16(),
                    reason: "not a Home Assistant reply".into(),
                },
            })
    }

    /// One request with the bearer token, to the session's own URL only. A 401: one refresh, then one retry.
    async fn rest(
        &mut self,
        build: impl Fn(&reqwest::Client, &str) -> reqwest::RequestBuilder,
    ) -> Result<reqwest::Response, HaCallError> {
        let mut refreshed = false;
        loop {
            let Some(session) = &self.session else {
                return Err(HaCallError::LoggedOut);
            };
            let reply = build(&self.ha.client, &session.url)
                .bearer_auth(session.access_token.expose())
                .send()
                .await
                .map_err(call_error)?;
            if reply.status() != reqwest::StatusCode::UNAUTHORIZED || refreshed {
                return Ok(reply);
            }
            log::line("request answered 401; refreshing the token");
            refreshed = true;
            match self.refresh().await {
                Refreshed::Ok => {}
                Refreshed::Gone => return Err(HaCallError::LoggedOut),
                Refreshed::Failed => return Err(HaCallError::Unreachable),
            }
        }
    }

    async fn refresh(&mut self) -> Refreshed {
        let Some(session) = self.session.clone() else {
            return Refreshed::Gone;
        };
        let answer = login::refresh(
            &self.ha.client,
            &session.url,
            &session.refresh_token,
            self.clock.now_ms(),
        )
        .await;
        match answer {
            Ok((access_token, expires_at_ms)) => {
                let next = HaSessionFile {
                    access_token,
                    expires_at_ms,
                    ..session
                };
                match self.ha.store_refreshed(&next) {
                    Stored::Written => log::line("token refreshed"),
                    Stored::Failed => log::line("token refreshed, not saved"),
                    Stored::NotOurs => {
                        log::line("token refreshed for a session that has ended");
                        self.reload();
                        return Refreshed::Gone;
                    }
                }
                self.needs_refresh = false;
                self.set_session(Some(next));
                Refreshed::Ok
            }
            Err(RefreshError::Revoked) => {
                log::line("refresh refused (the login was revoked); logged out");
                if !self.ha.erase_revoked(&session.refresh_token) {
                    // Another login replaced it meanwhile.
                    self.reload();
                    return Refreshed::Gone;
                }
                self.set_session(None);
                self.set_status(HaStatus::LoggedOut);
                if self.ha.env_login.is_some() {
                    log::line("env login: logging in again");
                    let (ha, clock) = (self.ha.clone(), self.clock.clone());
                    tokio::spawn(async move { ha.env_login_at_start(&*clock).await });
                }
                Refreshed::Gone
            }
            Err(RefreshError::Failed(why)) => {
                log::line(&format!(
                    "refresh failed ({why}); trying again after the backoff"
                ));
                self.needs_refresh = true;
                Refreshed::Failed
            }
        }
    }
}

/// One live socket: its message ids, the subscription, the watched entity's table and the ping state.
struct Live {
    socket: Socket,
    last_id: u64,
    subscription: Option<u64>,
    watched: Option<String>,
    table: EntityTable,
    next_ping: Instant,
    /// The ping waiting for its pong, and by when.
    pong: Option<(u64, Instant)>,
}

impl Live {
    fn new(socket: Socket) -> Live {
        Live {
            socket,
            last_id: 0,
            subscription: None,
            watched: None,
            table: EntityTable::new(),
            next_ping: Instant::now() + PING_EVERY,
            pong: None,
        }
    }

    fn next_id(&mut self) -> u64 {
        self.last_id += 1;
        self.last_id
    }

    async fn send(&mut self, text: String) -> Result<(), ()> {
        self.socket
            .send(Message::Text(text.into()))
            .await
            .map_err(|_| ())
    }

    /// Unsubscribes the old entity (if any), then subscribes `watched` (if any). A new subscription starts a new
    /// table, so its first state goes out.
    async fn watch(&mut self, watched: Option<String>) -> Result<(), ()> {
        if let Some(old) = self.subscription.take() {
            let id = self.next_id();
            self.send(ws::unsubscribe(id, old)).await?;
        }
        self.table = EntityTable::new();
        self.watched = watched;
        match self.watched.clone() {
            Some(entity) => {
                let id = self.next_id();
                self.send(ws::subscribe_entities(id, &[entity.as_str()]))
                    .await?;
                self.subscription = Some(id);
                log::line(&format!("watching {entity}"));
            }
            None => log::line("nothing to watch"),
        }
        Ok(())
    }

    async fn ping(&mut self) -> Result<(), ()> {
        let id = self.next_id();
        self.send(ws::ping(id)).await?;
        let now = Instant::now();
        self.pong = Some((id, now + PONG_WITHIN));
        self.next_ping = now + PING_EVERY;
        Ok(())
    }

    async fn close(mut self) {
        let _ = timeout(Duration::from_secs(1), self.socket.close(None)).await;
    }
}

/// Opens the socket and authenticates: `auth_required` → `auth` → `auth_ok` / `auth_invalid`, each step within the
/// request timeout.
async fn open(session: &HaSessionFile) -> Result<Socket, OpenError> {
    let Some(url) = ws::websocket_url(&session.url) else {
        return Err(OpenError::Unreachable);
    };
    let config = WebSocketConfig::default()
        .max_message_size(Some(MAX_MESSAGE_BYTES))
        .max_frame_size(Some(MAX_MESSAGE_BYTES));
    let connected = timeout(
        REQUEST_TIMEOUT,
        tokio_tungstenite::connect_async_with_config(url.as_str(), Some(config), false),
    )
    .await;
    let mut socket = match connected {
        Ok(Ok((socket, _))) => socket,
        Ok(Err(e)) => {
            log::line(&format!("socket not opened: {}", ws_error_kind(&e)));
            return Err(OpenError::Unreachable);
        }
        Err(_) => {
            log::line("socket not opened: timed out");
            return Err(OpenError::Unreachable);
        }
    };
    if next_message(&mut socket).await? != Incoming::AuthRequired {
        log::line("socket: no auth_required; not Home Assistant");
        return Err(OpenError::Unreachable);
    }
    if socket
        .send(Message::Text(ws::auth(&session.access_token).into()))
        .await
        .is_err()
    {
        log::line("socket dropped during auth");
        return Err(OpenError::Unreachable);
    }
    match next_message(&mut socket).await? {
        Incoming::AuthOk => Ok(socket),
        Incoming::AuthInvalid => Err(OpenError::AuthInvalid),
        _ => {
            log::line("socket: no auth answer");
            Err(OpenError::Unreachable)
        }
    }
}

/// The next message during the auth, within the request timeout.
async fn next_message(socket: &mut Socket) -> Result<Incoming, OpenError> {
    let read = async {
        loop {
            match socket.next().await {
                Some(Ok(Message::Text(text))) => return ws::parse(text.as_str()),
                Some(Ok(Message::Close(_))) | Some(Err(_)) | None => return None,
                Some(Ok(_)) => {}
            }
        }
    };
    match timeout(REQUEST_TIMEOUT, read).await {
        Ok(Some(message)) => Ok(message),
        Ok(None) => {
            log::line("socket dropped during auth");
            Err(OpenError::Unreachable)
        }
        Err(_) => {
            log::line("socket: auth timed out");
            Err(OpenError::Unreachable)
        }
    }
}

/// A kind only: an error's own text could name the URL.
fn ws_error_kind(e: &tokio_tungstenite::tungstenite::Error) -> String {
    use tokio_tungstenite::tungstenite::Error;
    match e {
        Error::Io(_) => "can't connect".into(),
        Error::Tls(_) => "TLS failed".into(),
        Error::Http(reply) => format!("HTTP {}", reply.status().as_u16()),
        _ => "no reply".into(),
    }
}

/// A Home Assistant domain or service name: `[a-z0-9_]+`.
fn is_name(s: &str) -> bool {
    !s.is_empty()
        && s.bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
}

fn refused(status: reqwest::StatusCode) -> HaCallError {
    log::line(&format!("request refused: HTTP {}", status.as_u16()));
    match status.as_u16() {
        502..=504 => HaCallError::Unreachable,
        s => HaCallError::Refused {
            status: s,
            reason: status
                .canonical_reason()
                .map_or_else(|| format!("HTTP {s}"), String::from),
        },
    }
}

fn call_error(e: reqwest::Error) -> HaCallError {
    let e = e.without_url();
    if e.is_timeout() {
        log::line("request failed: timed out");
        return HaCallError::Timeout;
    }
    let kind = if e.is_connect() {
        "can't connect"
    } else {
        "no reply"
    };
    log::line(&format!("request failed: {kind}"));
    HaCallError::Unreachable
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}
