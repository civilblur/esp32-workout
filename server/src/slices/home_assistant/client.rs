//! The connection to Home Assistant for the web app (plan 6e, Task 6e-3): one tokio task owns the WebSocket and the
//! session, by NERV OS's `HaService` rules (ported, not copied). Callers talk to it through `HaHandle` (an mpsc), so
//! one refresh at a time holds by construction.
//!
//! - Auth with the access token in the `auth` message (never in a URL), then `subscribe_entities` with only the
//!   watched entities: the `ha_settings` record's `media_player.entity_id`, and its `media_volume.entity_id` (the
//!   Volume control, whose level the web's media bar shows) when that is another, re-read on every store change.
//! - Refresh 60 s before expiry, before a connect with a stale token, on a REST 401 (one refresh, then one retry) and
//!   after the first `auth_invalid`. A refresh answered `invalid_grant` or `access_denied` erases the session file
//!   (logged out; with the env login set, that login runs once more, also after a web login); any other failure, a proxy's HTML 403 included,
//!   keeps it and is tried again after the backoff.
//! - Backoff 1 s, doubling, capped at 30 s, reset by a successful connect. TRY AGAIN (`HaState::retry`) ends a
//!   backoff (or a parked wait) at once and resets it. A ping every 30 s; no pong within 10 s
//!   drops the socket.
//! - Every log line goes through `ha::log`, without a token or a URL.

use crate::clock::Clock;
use crate::slices::home_assistant::login::{self, REQUEST_TIMEOUT, RefreshError};
use crate::slices::home_assistant::rest;
use crate::slices::home_assistant::session_file::HaSessionFile;
use crate::slices::home_assistant::ws::{self, Incoming, Live, OpenError};
use crate::slices::home_assistant::{HaState, Stored, env_retry_delay, log};
use crate::slices::records::Records;
use futures_util::{FutureExt, StreamExt};
use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::sync::{Notify, broadcast, mpsc, oneshot, watch};
use tokio::time::{Instant, sleep_until, timeout};
use tokio_tungstenite::tungstenite::Message;

pub use super::ws::{PING_EVERY, PONG_WITHIN};

/// The refresh goes this long before the access token expires.
pub const REFRESH_MARGIN_MS: i64 = 60_000;
const MAX_REFRESH_WAIT_MS: i64 = 24 * 60 * 60 * 1000;
/// At least this long between two refreshes, however short the token's `expires_in` (a tiny one would otherwise
/// make refreshes run back to back).
pub const MIN_REFRESH_WAIT_MS: i64 = 30_000;
/// Room for a burst of state changes to a slow reader (the changes channel); a reader that falls further behind
/// gets `Lagged` and reads `snapshot()` instead.
pub const EVENTS_CAPACITY: usize = 64;
const COMMANDS_CAPACITY: usize = 32;
/// The longest watched entity id accepted (Home Assistant's own ids are far shorter).
pub const MAX_ENTITY_ID_BYTES: usize = 255;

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

/// What the task tells its subscribers: every status change, and every real change of a watched entity's trimmed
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

/// The entities of a service call: one (sent as a string) or several (a list, GLOSSARY "Alarm speaker": the rest
/// alarm test on every Alarm speaker in one call).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EntityIds(pub Vec<String>);

impl EntityIds {
    /// `entity_id` as Home Assistant takes it: a string for one, a list for several.
    pub fn to_json(&self) -> Value {
        match self.0.as_slice() {
            [one] => Value::String(one.clone()),
            many => Value::Array(many.iter().cloned().map(Value::String).collect()),
        }
    }
}

impl From<&str> for EntityIds {
    fn from(id: &str) -> Self {
        EntityIds(vec![id.to_string()])
    }
}

impl From<String> for EntityIds {
    fn from(id: String) -> Self {
        EntityIds(vec![id])
    }
}

impl From<Vec<String>> for EntityIds {
    fn from(ids: Vec<String>) -> Self {
        EntityIds(ids)
    }
}

/// A service call: `POST /api/services/<domain>/<service>` with `{"entity_id", ...data}`.
#[derive(Debug, Clone, PartialEq)]
pub struct ServiceCall {
    pub domain: String,
    pub service: String,
    pub entity_id: EntityIds,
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

/// One entry of `GET /api/services`: a domain and the names of its services (their field descriptions are not
/// kept).
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct ServiceDomainJson {
    pub domain: String,
    #[serde(default, deserialize_with = "service_names")]
    pub services: Vec<String>,
}

/// The keys of `{"<service>": {…}, …}`, in order.
fn service_names<'de, D: serde::Deserializer<'de>>(d: D) -> Result<Vec<String>, D::Error> {
    let map: std::collections::BTreeMap<String, serde::de::IgnoredAny> =
        Deserialize::deserialize(d)?;
    Ok(map.into_keys().collect())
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
    /// The web session that asked ended before the call was sent (`call_while`): nothing was sent.
    SessionEnded,
}

/// A check the task runs just before it sends a call (the first try and a retry after a 401): false stops it.
pub type StillAllowed = Box<dyn Fn() -> bool + Send + Sync>;

enum Command {
    Call(
        ServiceCall,
        Option<StillAllowed>,
        oneshot::Sender<Result<(), HaCallError>>,
    ),
    FetchStates(oneshot::Sender<Result<Vec<EntityStateJson>, HaCallError>>),
    FetchServices(oneshot::Sender<Result<Vec<ServiceDomainJson>, HaCallError>>),
}

impl Command {
    /// The caller stopped waiting (its 10 s passed, or it was dropped).
    fn given_up(&self) -> bool {
        match self {
            Command::Call(_, _, reply) => reply.is_closed(),
            Command::FetchStates(reply) => reply.is_closed(),
            Command::FetchServices(reply) => reply.is_closed(),
        }
    }
}

/// The status and the session generation it belongs to: every session change (login, logout, env login) bumps the
/// generation, so a status the task sets for a session that has since ended is dropped.
struct StatusSlot {
    status: HaStatus,
    generation: u64,
    /// Each watched entity's last `HaEvent::State` while it holds: connected, and still watched. Set and cleared
    /// under this lock with the events, so `snapshot()` never contradicts the events around it.
    current: Vec<HaEvent>,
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
    /// Rung by TRY AGAIN (`HaState::retry`): a backoff (or a parked wait) ends now.
    retry: Notify,
    /// Counts the attempts that ended (a connect, the env login's try), for TRY AGAIN to wait on.
    attempts: watch::Sender<u64>,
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
                    current: Vec::new(),
                }),
                events: broadcast::channel(EVENTS_CAPACITY).0,
                commands,
                waiting: Mutex::new(Some(waiting)),
                running: AtomicBool::new(false),
                session_changed: Notify::new(),
                retry: Notify::new(),
                attempts: watch::channel(0).0,
            }),
        }
    }

    pub fn status(&self) -> HaStatus {
        lock(&self.shared.slot).status
    }

    pub fn subscribe(&self) -> broadcast::Receiver<HaEvent> {
        self.shared.events.subscribe()
    }

    /// The watched entities' last states (each an `HaEvent::State`), while connected and still watched; else none.
    pub fn current_states(&self) -> Vec<HaEvent> {
        lock(&self.shared.slot).current.clone()
    }

    /// The status and the current states, read together: what a reader that joins (or lagged) needs to catch up.
    pub fn snapshot(&self) -> (HaStatus, Vec<HaEvent>) {
        let slot = lock(&self.shared.slot);
        (slot.status, slot.current.clone())
    }

    pub async fn call(&self, call: ServiceCall) -> Result<(), HaCallError> {
        self.ask(|reply| Command::Call(call, None, reply)).await
    }

    /// As `call`, but the task asks `allowed` just before each send (a call can wait in the queue, and a retry
    /// follows a refresh); false sends nothing more and answers `SessionEnded`. The web app's actions pass "the web
    /// session that asked is still alive".
    pub async fn call_while(
        &self,
        call: ServiceCall,
        allowed: impl Fn() -> bool + Send + Sync + 'static,
    ) -> Result<(), HaCallError> {
        self.ask(|reply| Command::Call(call, Some(Box::new(allowed)), reply))
            .await
    }

    /// How many calls and fetches wait in the task's queue (for tests that sequence on it).
    pub fn queued_commands(&self) -> usize {
        COMMANDS_CAPACITY - self.shared.commands.capacity()
    }

    pub async fn fetch_states(&self) -> Result<Vec<EntityStateJson>, HaCallError> {
        self.ask(Command::FetchStates).await
    }

    /// `GET /api/services`, by the same rules as `fetch_states`.
    pub async fn fetch_services(&self) -> Result<Vec<ServiceDomainJson>, HaCallError> {
        self.ask(Command::FetchServices).await
    }

    /// Only while connected; any other status answers at once. The whole ask, its wait in the queue included, is
    /// capped at the request timeout (10 s): past it, `Timeout`, while the task finishes the request on its own.
    async fn ask<T>(
        &self,
        command: impl FnOnce(oneshot::Sender<Result<T, HaCallError>>) -> Command,
    ) -> Result<T, HaCallError> {
        match self.status() {
            HaStatus::LoggedOut => return Err(HaCallError::LoggedOut),
            HaStatus::Connecting | HaStatus::Unreachable => return Err(HaCallError::Unreachable),
            HaStatus::Connected => {}
        }
        if !self.shared.running.load(Ordering::SeqCst) {
            return Err(HaCallError::Unreachable);
        }
        let (reply, answer) = oneshot::channel();
        let asked = async {
            self.shared
                .commands
                .send(command(reply))
                .await
                .map_err(|_| HaCallError::Unreachable)?;
            answer.await.unwrap_or(Err(HaCallError::Unreachable))
        };
        timeout(REQUEST_TIMEOUT, asked)
            .await
            .unwrap_or(Err(HaCallError::Timeout))
    }

    /// TRY AGAIN: a backoff (or a parked wait) of the task ends now, the backoff reset.
    pub(crate) fn retry_now(&self) {
        self.shared.retry.notify_one();
    }

    /// Changes each time an attempt to reach Home Assistant ends (`attempt_done`).
    pub fn attempts(&self) -> watch::Receiver<u64> {
        self.shared.attempts.subscribe()
    }

    /// An attempt ended: connected, failed, or the env login's try answered.
    pub(crate) fn attempt_done(&self) {
        self.shared.attempts.send_modify(|n| *n = n.wrapping_add(1));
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

    /// Bumped by every session change (login, logout, env login): what was read from Home Assistant under another
    /// generation belongs to another session.
    pub(crate) fn generation(&self) -> u64 {
        lock(&self.shared.slot).generation
    }

    /// Sets the status for the session of `generation`; dropped when the session has changed since.
    fn set_for(&self, generation: u64, status: HaStatus) {
        let mut slot = lock(&self.shared.slot);
        if slot.generation == generation {
            self.put(&mut slot, status);
        }
    }

    /// Under the slot's lock, so the events go out in the order the statuses were set. Any status but `connected`
    /// forgets the current state (a new subscription sends its first state again).
    fn put(&self, slot: &mut StatusSlot, status: HaStatus) {
        if status != HaStatus::Connected {
            slot.current.clear();
        }
        if slot.status != status {
            slot.status = status;
            let _ = self.shared.events.send(HaEvent::Status(status));
        }
    }

    /// A state of the session of `generation`; dropped (neither kept nor sent) when that session has changed since or
    /// the status isn't `connected`, so a state read just after a logout never shows.
    fn send_state(&self, generation: u64, entity_id: String, state: String, attributes: Value) {
        let mut slot = lock(&self.shared.slot);
        if slot.generation != generation || slot.status != HaStatus::Connected {
            return;
        }
        slot.current
            .retain(|e| !matches!(e, HaEvent::State { entity_id: id, .. } if *id == entity_id));
        let event = HaEvent::State {
            entity_id,
            state,
            attributes,
        };
        slot.current.push(event.clone());
        let _ = self.shared.events.send(event);
    }

    /// The watched entities changed: their old states no longer hold.
    fn forget_states(&self) {
        lock(&self.shared.slot).current.clear();
    }

    /// Home Assistant removed `entity_id`: its state no longer holds.
    fn forget_state_of(&self, entity_id: &str) {
        lock(&self.shared.slot)
            .current
            .retain(|e| !matches!(e, HaEvent::State { entity_id: id, .. } if id == entity_id));
    }
}

/// Starts the connection task of `ha` (once; a second call does nothing). It connects at once when there is a session
/// file, and otherwise waits for a login.
pub fn spawn(ha: Arc<HaState>, records: Arc<Records>, clock: Arc<dyn Clock>) {
    let handle = ha.connection.clone();
    let Some(commands) = lock(&handle.shared.waiting).take() else {
        return;
    };
    handle.shared.running.store(true, Ordering::SeqCst);
    // The status is right before the first request reaches the server.
    handle.reset(ha.session().is_some());
    let store_changes = records.subscribe_changes();
    let task = Task {
        generation: handle.generation(),
        status: handle.status(),
        ha,
        records,
        clock,
        handle,
        commands,
        store_changes,
        session: None,
        epoch: 0,
        refresh_at: None,
        attempt: 0,
        auth_refreshed: false,
        needs_refresh: false,
        refused: RefusedOnce::default(),
    };
    tokio::spawn(task.run());
}

/// How a connection ended.
enum Next {
    /// Dropped or failed: wait out the backoff, then connect again.
    Backoff,
    /// The session changed (logged out, replaced): start over with the file as it is now.
    Reload,
    /// Home Assistant's address isn't allowed (`address.rs`): no retry; wait for the session to change.
    Park,
}

/// How a refresh went.
enum Refreshed {
    Ok,
    /// The session is gone (revoked, logged out, replaced).
    Gone,
    /// Not refreshed; the session is kept and the refresh tried again after the backoff.
    Failed,
    /// Home Assistant's name resolves to an address it can't be at: nothing was sent; not tried again.
    NotAllowed,
}

struct Task {
    ha: Arc<HaState>,
    records: Arc<Records>,
    clock: Arc<dyn Clock>,
    handle: HaHandle,
    commands: mpsc::Receiver<Command>,
    store_changes: watch::Receiver<i64>,
    /// The session generation the task last read the file at.
    generation: u64,
    /// The status the task last set (put back when a session change turns out to be none).
    status: HaStatus,
    session: Option<HaSessionFile>,
    /// Bumped whenever `session` becomes another session (or none), wherever that happens (a re-read after a login,
    /// a refresh that found the file replaced, a revocation). A socket or a wait opened for one epoch ends when it
    /// changes, so the old socket never outlives its session.
    epoch: u64,
    /// When the next refresh is due (scheduled from `expires_at_ms` by `AppState.clock`), or its retry.
    refresh_at: Option<Instant>,
    /// Backoff steps taken since the last successful connect.
    attempt: u32,
    /// An `auth_invalid` was answered with a refresh; the next one only backs off.
    auth_refreshed: bool,
    /// A refresh failed (not revoked): the next connect refreshes first.
    needs_refresh: bool,
    /// The media player id last refused, so its refusal is logged once.
    refused: RefusedOnce,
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
                Next::Park => {
                    self.set_status(HaStatus::Unreachable);
                    self.handle.attempt_done();
                    log::line(
                        "not connecting: the address isn't allowed; waiting for another login",
                    );
                    self.wait(None).await;
                }
                Next::Backoff => {
                    self.set_status(HaStatus::Unreachable);
                    self.handle.attempt_done();
                    let delay = env_retry_delay(self.attempt);
                    self.attempt = self.attempt.saturating_add(1);
                    log::line(&format!("connecting again in {} s", delay.as_secs()));
                    self.wait(Some(delay)).await;
                }
            }
        }
    }

    fn set_status(&mut self, status: HaStatus) {
        self.status = status;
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
        if same {
            // `session_changed` showed `connecting` (or `logged_out`) at once; the session is the one held (a logout
            // whose erase failed, say), so the task's own status goes back.
            self.handle.set_for(self.generation, self.status);
        } else {
            self.attempt = 0;
            self.auth_refreshed = false;
            self.needs_refresh = false;
            self.replace_session(next);
        }
        !same
    }

    /// `session` becomes another one (or none): a new epoch.
    fn replace_session(&mut self, session: Option<HaSessionFile>) {
        self.epoch = self.epoch.wrapping_add(1);
        self.set_session(session);
    }

    fn set_session(&mut self, session: Option<HaSessionFile>) {
        self.refresh_at = session.as_ref().map(|s| {
            let wait_ms = s.expires_at_ms - REFRESH_MARGIN_MS - self.clock.now_ms();
            // Clamped: a file's expiry far in the future can't overflow the timer (a day is far above Home
            // Assistant's 30 min).
            Instant::now()
                + Duration::from_millis(
                    wait_ms.clamp(MIN_REFRESH_WAIT_MS, MAX_REFRESH_WAIT_MS) as u64
                )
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
        let epoch = self.epoch;
        loop {
            tokio::select! {
                biased;
                _ = shared.session_changed.notified() => {
                    if self.reload() {
                        return;
                    }
                }
                _ = shared.retry.notified(), if self.session.is_some() => {
                    log::line("trying again now (TRY AGAIN)");
                    self.attempt = 0;
                    return;
                }
                Some(command) = self.commands.recv() => {
                    self.serve(command).await;
                    if self.epoch != epoch {
                        return;
                    }
                }
                _ = sleep_until(deadline.unwrap_or_else(Instant::now)), if deadline.is_some() => return,
            }
        }
    }

    async fn connect_and_serve(&mut self) -> Next {
        // This attempt answers any TRY AGAIN rung before it: a wake left over would cut the next backoff short.
        let _ = self.handle.shared.retry.notified().now_or_never();
        if self.needs_refresh || self.is_stale() {
            match self.refresh().await {
                Refreshed::Ok => {}
                Refreshed::Gone => return Next::Reload,
                Refreshed::Failed => return Next::Backoff,
                Refreshed::NotAllowed => return Next::Park,
            }
        }
        let Some(session) = self.session.clone() else {
            return Next::Reload;
        };
        let epoch = self.epoch;
        self.set_status(HaStatus::Connecting);
        let socket = match ws::open(&session, self.ha.addresses()).await {
            Ok(socket) => socket,
            Err(OpenError::Unreachable) => return Next::Backoff,
            Err(OpenError::NotAllowed) => return Next::Park,
            Err(OpenError::AuthInvalid) => {
                if self.auth_refreshed {
                    log::line("socket auth invalid again; trying again after the backoff");
                    return Next::Backoff;
                }
                log::line("socket auth invalid; renewing the login");
                self.auth_refreshed = true;
                return match self.refresh().await {
                    Refreshed::Gone => Next::Reload,
                    Refreshed::NotAllowed => Next::Park,
                    Refreshed::Ok | Refreshed::Failed => Next::Backoff,
                };
            }
        };
        self.attempt = 0;
        self.auth_refreshed = false;
        self.set_status(HaStatus::Connected);
        self.handle.attempt_done();
        log::line("connected");
        let mut live = Live::new(socket);
        let next = self.serve_socket(&mut live, epoch).await;
        live.close().await;
        next
    }

    /// Serves the socket opened for the session of `epoch`; ends when that session ends or is replaced.
    async fn serve_socket(&mut self, live: &mut Live, epoch: u64) -> Next {
        // A login or logout that came while the socket opened: nothing is subscribed for an ended session.
        if self.handle.generation() != self.generation && self.reload() {
            log::line("session changed; socket closed");
            return Next::Reload;
        }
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
                            // Home Assistant removed a watched entity: its state no longer holds.
                            for gone in removed(&event, &live.watched) {
                                self.handle.forget_state_of(&gone);
                            }
                            for s in live.table.apply(&event) {
                                self.handle
                                    .send_state(self.generation, s.entity_id, s.state, s.attributes);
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
                    // Its refresh may have found the session revoked, or replaced by another login.
                    if self.epoch != epoch {
                        log::line("session changed; socket closed");
                        return Next::Reload;
                    }
                }
                Ok(()) = self.store_changes.changed() => {
                    let watched = self.watched();
                    if watched != live.watched {
                        self.handle.forget_states();
                        if live.watch(watched).await.is_err() {
                            log::line("socket dropped");
                            return Next::Backoff;
                        }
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
                        Refreshed::Ok if self.epoch == epoch => {}
                        Refreshed::Ok | Refreshed::Gone => return Next::Reload,
                        // The name now resolves to a refused address: the socket is dropped.
                        Refreshed::NotAllowed => return Next::Park,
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

    /// The watched entities: the `ha_settings` record's `media_player.entity_id`, then its `media_volume.entity_id`
    /// and `media_volume_level.entity_id` when another (GLOSSARY "Volume control", "Volume level"; absent or null:
    /// the one before), then its `reference_light.entity_id` (GLOSSARY "Relative brightness light", for the web's
    /// relative brightness; a light is watched with or without a player). No record or a hidden one: nothing; no
    /// player: no media entities. A media id that isn't `media_player.<[a-z0-9_]+>`, or a light id that isn't
    /// `light.<[a-z0-9_]+>`, of at most `MAX_ENTITY_ID_BYTES` is nothing too (it would reach the socket and the log):
    /// a refused player watches no media entity, a refused volume control or level only leaves itself out; the
    /// refusal is logged without the value.
    fn watched(&mut self) -> Vec<String> {
        let id = crate::ids::seed_id("ha_settings", "main");
        let found = self.records.get(&id);
        let record = match found {
            Ok(Some(r)) if !r.record.hidden => r.record,
            Ok(_) => return Vec::new(),
            Err(e) => {
                log::line(&format!("settings not read: {e}"));
                return Vec::new();
            }
        };
        let player = &record.data["media_player"]["entity_id"];
        let volume = &record.data["media_volume"]["entity_id"];
        let level = &record.data["media_volume_level"]["entity_id"];
        let light = &record.data["reference_light"]["entity_id"];
        let (player_id, volume_id, level_id) = (
            watched_id(player, "media_player"),
            watched_id(volume, "media_player"),
            watched_id(level, "media_player"),
        );
        let light_id = watched_id(light, "light");
        let refusal = match (&player_id, &volume_id, &level_id, &light_id) {
            (Err(()), ..) => Some("media player id refused"),
            (_, Err(()), ..) => Some("volume control id refused"),
            (_, _, Err(()), _) => Some("volume level id refused"),
            (.., Err(())) => Some("relative brightness light id refused"),
            _ => None,
        };
        match refusal {
            // Once per refused value, not on every store change while it stays.
            Some(line) => {
                let values = vec![player.clone(), volume.clone(), level.clone(), light.clone()];
                if self.refused.is_new(&Value::Array(values)) {
                    log::line(line);
                }
            }
            None => self.refused.clear(),
        }
        let mut watched: Vec<String> = Vec::new();
        if let Ok(Some(player_id)) = player_id {
            watched.push(player_id);
            for other in [volume_id, level_id].into_iter().flatten().flatten() {
                if !watched.contains(&other) {
                    watched.push(other);
                }
            }
        }
        if let Ok(Some(light_id)) = light_id {
            watched.push(light_id);
        }
        watched
    }

    /// A command whose caller has given up (its 10 s passed while it waited in the queue) is dropped unsent: a
    /// play/pause the page was told failed must not run later.
    async fn serve(&mut self, command: Command) {
        if command.given_up() {
            log::line("request dropped: its caller gave up");
            return;
        }
        match command {
            Command::Call(call, allowed, reply) => {
                let ended = || allowed.as_ref().is_some_and(|a| !a());
                if ended() {
                    log::line("request dropped: its web session ended");
                    let _ = reply.send(Err(HaCallError::SessionEnded));
                    return;
                }
                let stop = || {
                    if reply.is_closed() {
                        Some(HaCallError::Timeout)
                    } else if ended() {
                        Some(HaCallError::SessionEnded)
                    } else {
                        None
                    }
                };
                let r = self.call(&call, &stop).await;
                let _ = reply.send(r);
            }
            Command::FetchStates(reply) => {
                let r = self
                    .fetch_states(&|| reply.is_closed().then_some(HaCallError::Timeout))
                    .await;
                let _ = reply.send(r);
            }
            Command::FetchServices(reply) => {
                let r = self
                    .fetch_services(&|| reply.is_closed().then_some(HaCallError::Timeout))
                    .await;
                let _ = reply.send(r);
            }
        }
    }

    async fn call(
        &mut self,
        call: &ServiceCall,
        stop: &(dyn Fn() -> Option<HaCallError> + Sync),
    ) -> Result<(), HaCallError> {
        let (path, body) = rest::service_request(call)?;
        let reply = self
            .rest(stop, |client, url| {
                client.post(format!("{url}{path}")).json(&body)
            })
            .await?;
        rest::call_answer(&reply)
    }

    async fn fetch_states(
        &mut self,
        stop: &(dyn Fn() -> Option<HaCallError> + Sync),
    ) -> Result<Vec<EntityStateJson>, HaCallError> {
        let reply = self
            .rest(stop, |client, url| client.get(format!("{url}/api/states")))
            .await?;
        rest::read_list(reply).await
    }

    async fn fetch_services(
        &mut self,
        stop: &(dyn Fn() -> Option<HaCallError> + Sync),
    ) -> Result<Vec<ServiceDomainJson>, HaCallError> {
        let reply = self
            .rest(stop, |client, url| {
                client.get(format!("{url}/api/services"))
            })
            .await?;
        rest::read_list(reply).await
    }

    /// One request with the session's bearer token, to its own URL only. A 401: one refresh, then one retry (with
    /// the new session, when another login replaced it meanwhile), unless `stop` says otherwise meanwhile (the caller
    /// gave up, or its web session ended): then the retry is not sent (a play/pause the page was told failed must not
    /// run later) and the answer is `stop`'s.
    async fn rest(
        &mut self,
        stop: &(dyn Fn() -> Option<HaCallError> + Sync),
        build: impl Fn(&reqwest::Client, &str) -> reqwest::RequestBuilder,
    ) -> Result<reqwest::Response, HaCallError> {
        let mut refreshed = false;
        loop {
            let Some(session) = &self.session else {
                return Err(HaCallError::LoggedOut);
            };
            let reply = rest::send(&self.ha.client, session, &build).await?;
            if reply.status() != reqwest::StatusCode::UNAUTHORIZED || refreshed {
                return Ok(reply);
            }
            log::line("request answered 401; renewing the login");
            refreshed = true;
            match self.refresh().await {
                Refreshed::Ok => {}
                Refreshed::Gone if self.session.is_some() => {
                    log::line("session replaced meanwhile; trying with the new one");
                }
                Refreshed::Gone => return Err(HaCallError::LoggedOut),
                Refreshed::Failed => return Err(HaCallError::Unreachable),
                Refreshed::NotAllowed => {
                    return Err(HaCallError::Refused {
                        status: 0,
                        reason: "address not allowed".into(),
                    });
                }
            }
            if let Some(e) = stop() {
                log::line("retry dropped: its caller gave up or its web session ended");
                return Err(e);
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
                    Stored::Written => log::line("login renewed"),
                    Stored::Failed => log::line("login renewed, not saved"),
                    Stored::NotOurs => {
                        log::line("login renewed for a session that has ended");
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
                self.replace_session(None);
                self.set_status(HaStatus::LoggedOut);
                if self.ha.env_login.is_some() {
                    // A revoked web login goes back to the env login too.
                    log::line("env login: logging in again");
                    self.ha.run_env_login(self.clock.clone());
                }
                Refreshed::Gone
            }
            Err(RefreshError::NotAllowed) => {
                log::line("refresh refused: the address isn't allowed");
                Refreshed::NotAllowed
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

/// An `ha_settings` entity's `entity_id` (`media_player`, `media_volume`, `media_volume_level`, `reference_light`)
/// as the id to watch: null, absent or `""` is none; a `<domain>.<object id>` is that id; anything else is refused
/// (`Err`).
fn watched_id(raw: &Value, domain: &str) -> Result<Option<String>, ()> {
    match raw {
        Value::Null => Ok(None),
        Value::String(id) if id.is_empty() => Ok(None),
        Value::String(id) if entity_domain(id) == Some(domain) => Ok(Some(id.clone())),
        _ => Err(()),
    }
}

/// The `watched` entities a `subscribe_entities` event removes (`"r"`). A removal is applied after the event's
/// additions and changes, so the event can't bring the entity back.
fn removed(event: &Value, watched: &[String]) -> Vec<String> {
    let Some(r) = event["r"].as_array() else {
        return Vec::new();
    };
    watched
        .iter()
        .filter(|w| r.iter().any(|id| id.as_str() == Some(w.as_str())))
        .cloned()
        .collect()
}

/// Remembers the last refused value by its hash only (the value itself may be anything and is never logged).
#[derive(Debug, Default)]
struct RefusedOnce {
    last: Option<u64>,
}

impl RefusedOnce {
    /// True when `raw` is not the value refused last time (and remembers it).
    fn is_new(&mut self, raw: &Value) -> bool {
        use std::hash::{DefaultHasher, Hash, Hasher};
        let mut h = DefaultHasher::new();
        raw.to_string().hash(&mut h);
        let hash = h.finish();
        let new = self.last != Some(hash);
        self.last = Some(hash);
        new
    }

    /// A good id (or none) was read: the next refusal is logged again.
    fn clear(&mut self) {
        self.last = None;
    }
}

/// The domain of an entity id of the form `<domain>.<object id>`, both `[a-z0-9_]+` (one `.`), the whole at most
/// `MAX_ENTITY_ID_BYTES`; `None` for anything else. The one check every entity id from outside goes through (the
/// watched player, a web action, a picker option).
pub fn entity_domain(id: &str) -> Option<&str> {
    if id.len() > MAX_ENTITY_ID_BYTES {
        return None;
    }
    let (domain, object) = id.split_once('.')?;
    (rest::is_name(domain) && rest::is_name(object)).then_some(domain)
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn watched_ids() {
        const MP: &str = "media_player";
        assert_eq!(watched_id(&Value::Null, MP), Ok(None));
        assert_eq!(watched_id(&json!(""), MP), Ok(None));
        assert_eq!(
            watched_id(&json!("media_player.kitchen_2"), MP),
            Ok(Some("media_player.kitchen_2".into()))
        );
        assert_eq!(
            watched_id(&json!("light.desk"), "light"),
            Ok(Some("light.desk".into()))
        );
        for bad in [
            json!("light.x"),
            json!("media_player.a\nb"),
            json!(3),
            json!({}),
        ] {
            assert_eq!(watched_id(&bad, MP), Err(()), "{bad}");
        }
        assert_eq!(watched_id(&json!("media_player.x"), "light"), Err(()));
    }

    #[test]
    fn a_refusal_is_logged_once_per_value() {
        let mut once = RefusedOnce::default();
        assert!(once.is_new(&json!("light.a")));
        assert!(!once.is_new(&json!("light.a")));
        assert!(once.is_new(&json!("light.b")));
        once.clear();
        assert!(once.is_new(&json!("light.b")));
    }
}
