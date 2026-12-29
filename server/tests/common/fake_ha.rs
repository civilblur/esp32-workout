//! A fake Home Assistant on 127.0.0.1 for the server's Home Assistant tests: the login flow, the token endpoint
//! (code exchange and refresh), revocation, `/api/states`, `/api/services`, `/api/services/<domain>/<service>` and
//! `/api/websocket` (auth, `subscribe_entities`, ping), scripted per test through `FakeHa::script`, recording every
//! call. A test waits for what the fake saw with `wait_until`, never with a fixed sleep.

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{Path, State};
use axum::http::{HeaderMap, StatusCode, Uri};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post};
use axum::{Form, Json, Router};
use serde_json::{Value, json};
use std::collections::{HashMap, VecDeque};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::sync::{Notify, mpsc, watch};
use tokio::time::Instant;

pub const USERNAME: &str = "fake-user";
pub const PASSWORD: &str = "fake-password-5d1e8b";
pub const CODE: &str = "246810";
pub const ACCESS_TOKEN: &str = "fake-access-token-91c4f2";
pub const REFRESH_TOKEN: &str = "fake-refresh-token-a7e3d0";
pub const AUTH_CODE: &str = "fake-auth-code-3b6f19";
pub const EXPIRES_IN_S: i64 = 1800;

/// How the fake answers one refresh grant.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RefreshAnswer {
    Ok,
    /// 400 `{"error":"invalid_grant"}`.
    InvalidGrant,
    /// 403 `{"error":"access_denied"}`.
    AccessDenied,
    /// 403 with an HTML page, as a proxy in front of Home Assistant.
    Html403,
    /// 200 with a JSON body over the server's token reply cap.
    Huge,
}

/// What the fake answers. The defaults log `USERNAME` / `PASSWORD` in without a code.
#[derive(Debug, Clone)]
pub struct Script {
    pub username: String,
    pub password: String,
    /// The credentials step asks for a code (`step_id` `mfa`).
    pub two_factor: bool,
    pub code: String,
    /// The credentials step answers this form error (`errors.base`) whatever was typed.
    pub form_error: Option<String>,
    /// The credentials step aborts the flow with this reason.
    pub abort_reason: Option<String>,
    /// The next this many `POST /auth/login_flow` answer 503 (a proxy in front of a Home Assistant still starting).
    pub unavailable: u32,
    /// `POST /auth/login_flow` answers its form padded over the server's login reply cap.
    pub huge_flow_reply: bool,
    /// `POST /auth/revoke` answers 500.
    pub revoke_fails: bool,
    /// The next this many code steps answer 503 (Home Assistant away for a moment; the flow stays open).
    pub code_unavailable: u32,
    /// The code step answers 404, as a Home Assistant that forgot the flow (restarted, or its own timeout).
    pub forget_flows: bool,
    /// `POST /auth/token` records the call, then waits for this before answering.
    pub token_gate: Option<Arc<Notify>>,
    /// A login flow step (`POST /auth/login_flow/{id}`) waits for this before it is recorded and answered (so the
    /// script can change while it waits).
    pub flow_gate: Option<Arc<Notify>>,
    /// A refresh grant decides its answer, then waits for this before sending it (so the session file can change
    /// while a refresh that will succeed is on its way).
    pub refresh_gate: Option<Arc<Notify>>,
    /// The answers of the next refresh grants, in order; when empty, `Ok`.
    pub refresh_answers: VecDeque<RefreshAnswer>,
    /// The `expires_in` of a refreshed token.
    pub refresh_expires_in: i64,
    /// An accepted socket waits for this before it sends `auth_required`.
    pub ws_gate: Option<Arc<Notify>>,
    /// The next this many socket auths answer `auth_invalid`, whatever the token.
    pub auth_invalid: u32,
    /// The socket answers `ping` with `pong`.
    pub answer_pings: bool,
    /// The compressed states (`{"s": …, "a": {…}}`) a subscription's first `"a"` event carries, by entity id.
    pub entities: HashMap<String, Value>,
    /// What `GET /api/states` answers.
    pub states: Value,
    /// `GET /api/states` records the call and never answers.
    pub states_hang: bool,
    /// `GET /api/states` records the call, then waits for this before answering.
    pub states_gate: Option<Arc<Notify>>,
    /// What `GET /api/services` answers (`[{"domain", "services": {name: {…}}}]`).
    pub services: Value,
    /// What `POST /api/services/…` answers: status and body.
    pub service_status: u16,
    pub service_body: String,
}

impl Default for Script {
    fn default() -> Self {
        Script {
            username: USERNAME.into(),
            password: PASSWORD.into(),
            two_factor: false,
            code: CODE.into(),
            form_error: None,
            abort_reason: None,
            unavailable: 0,
            huge_flow_reply: false,
            revoke_fails: false,
            code_unavailable: 0,
            forget_flows: false,
            token_gate: None,
            flow_gate: None,
            refresh_gate: None,
            refresh_answers: VecDeque::new(),
            refresh_expires_in: EXPIRES_IN_S,
            ws_gate: None,
            auth_invalid: 0,
            answer_pings: true,
            entities: HashMap::new(),
            states: json!([]),
            states_hang: false,
            states_gate: None,
            services: json!([]),
            service_status: 200,
            service_body: "[]".into(),
        }
    }
}

/// One request the fake got: its path and its body (JSON text, or the form as JSON).
#[derive(Debug, Clone)]
pub struct Call {
    pub path: String,
    pub body: Value,
}

/// What the WebSocket side saw.
#[derive(Debug, Clone, Default)]
pub struct WsLog {
    /// When each socket was accepted (tokio time, so paused-time tests can measure delays).
    pub connects: Vec<Instant>,
    /// The request URI of each socket (path and query).
    pub uris: Vec<String>,
    /// The access token of each `auth` message.
    pub auths: Vec<String>,
    /// The `entity_ids` of each `subscribe_entities`, in order.
    pub subscriptions: Vec<Vec<String>>,
    /// The `subscription` of each `unsubscribe_events`, in order.
    pub unsubscribes: Vec<u64>,
    pub pings: u32,
    /// Pongs sent (each one is in the client's socket by then).
    pub pongs: u32,
    /// Sockets that ended.
    pub closed: u32,
    /// `push_event`s sent (each one is in the client's socket by then).
    pub events: u32,
}

enum Ctl {
    Change(String, Value),
    /// One `subscribe_entities` event, as given, to every subscription.
    Event(Value),
    Drop,
}

#[derive(Default)]
struct Inner {
    script: Script,
    calls: Vec<Call>,
    flows: Vec<String>,
    next_flow: u32,
    /// The refresh tokens handed out, in order: `REFRESH_TOKEN`, then `REFRESH_TOKEN-2`, `-3` …
    refresh_tokens: Vec<String>,
    revoked: Vec<String>,
    /// When each refresh grant came (tokio time).
    refresh_times: Vec<Instant>,
    /// The access tokens Home Assistant takes now (`ACCESS_TOKEN` and those refreshes handed out).
    access_tokens: Vec<String>,
    refreshes: u32,
    /// Login flow steps that came to `flow_gate`.
    flow_steps_gated: u32,
    ws: WsLog,
    /// The live socket's control channel.
    ctl: Option<mpsc::UnboundedSender<Ctl>>,
}

struct Fake {
    inner: Mutex<Inner>,
    /// Bumped after every change the fake records, so `wait_until` wakes.
    changed: watch::Sender<u64>,
}

impl Fake {
    fn with<R>(&self, op: impl FnOnce(&mut Inner) -> R) -> R {
        let r = op(&mut self.inner.lock().unwrap());
        self.changed.send_modify(|n| *n += 1);
        r
    }
}

type Shared = Arc<Fake>;

#[derive(Clone)]
pub struct FakeHa {
    /// `http://127.0.0.1:<port>`
    pub url: String,
    fake: Shared,
}

impl FakeHa {
    pub async fn start(script: Script) -> FakeHa {
        let fake = Arc::new(Fake {
            inner: Mutex::new(Inner {
                script,
                access_tokens: vec![ACCESS_TOKEN.to_string()],
                ..Inner::default()
            }),
            changed: watch::Sender::new(0),
        });
        let app = Router::new()
            .route("/auth/login_flow", post(flow_start))
            .route("/auth/login_flow/{id}", post(flow_step))
            .route("/auth/token", post(token))
            .route("/auth/revoke", post(revoke))
            .route("/api/states", get(states))
            .route("/api/services", get(services))
            .route("/api/services/{domain}/{service}", post(service_call))
            .route("/api/websocket", get(websocket))
            .with_state(fake.clone());
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let addr = listener.local_addr().unwrap();
        tokio::spawn(async move { axum::serve(listener, app).await.unwrap() });
        FakeHa {
            url: format!("http://{addr}"),
            fake,
        }
    }

    pub fn script(&self, change: impl FnOnce(&mut Script)) {
        self.fake.with(|i| change(&mut i.script));
    }

    pub fn calls(&self) -> Vec<Call> {
        self.fake.inner.lock().unwrap().calls.clone()
    }

    /// The refresh tokens handed out so far, in order.
    pub fn refresh_tokens(&self) -> Vec<String> {
        self.fake.inner.lock().unwrap().refresh_tokens.clone()
    }

    /// The tokens `/auth/revoke` got, in order.
    pub fn revoked(&self) -> Vec<String> {
        self.calls_to("/auth/revoke")
            .iter()
            .map(|c| c.body["token"].as_str().unwrap_or_default().to_string())
            .collect()
    }

    /// The calls to one path.
    pub fn calls_to(&self, path: &str) -> Vec<Call> {
        self.calls()
            .into_iter()
            .filter(|c| c.path == path)
            .collect()
    }

    /// Login flow steps that came to `Script::flow_gate` (they wait there until it is notified).
    pub fn flow_steps_gated(&self) -> u32 {
        self.fake.inner.lock().unwrap().flow_steps_gated
    }

    /// The refresh grants `/auth/token` got.
    pub fn refresh_calls(&self) -> usize {
        self.calls_to("/auth/token")
            .iter()
            .filter(|c| c.body["grant_type"] == "refresh_token")
            .count()
    }

    /// When each refresh grant came (tokio time), in order.
    pub fn refresh_times(&self) -> Vec<Instant> {
        self.fake.inner.lock().unwrap().refresh_times.clone()
    }

    /// The access tokens the refreshes handed out, in order.
    pub fn refreshed_access_tokens(&self) -> Vec<String> {
        let n = self.fake.inner.lock().unwrap().refreshes;
        (1..=n).map(refreshed_token).collect()
    }

    pub fn ws(&self) -> WsLog {
        self.fake.inner.lock().unwrap().ws.clone()
    }

    /// From now on every access token handed out so far is refused (`401` on REST, `auth_invalid` on the socket).
    pub fn expire_access_tokens(&self) {
        self.fake.with(|i| i.access_tokens.clear());
    }

    /// Pushes a `"c"` change for `entity_id` to every subscription of the live socket that asked for it.
    pub fn push_change(&self, entity_id: &str, change: Value) {
        self.send(Ctl::Change(entity_id.to_string(), change));
    }

    /// Sends `event` (`{"a"|"c"|"r": …}`) as one event to every subscription of the live socket.
    pub fn push_event(&self, event: Value) {
        self.send(Ctl::Event(event));
    }

    /// Drops the live socket without a close frame (Home Assistant restarting).
    pub fn drop_socket(&self) {
        self.send(Ctl::Drop);
    }

    fn send(&self, ctl: Ctl) {
        let tx = self.fake.inner.lock().unwrap().ctl.clone();
        let sent = tx.expect("a live socket").send(ctl);
        assert!(sent.is_ok(), "a live socket");
    }

    /// Waits until `cond` holds for what the fake has recorded.
    pub async fn wait_until(&self, what: &str, cond: impl Fn(&FakeHa) -> bool) {
        let mut rx = self.fake.changed.subscribe();
        crate::common::within(what, async {
            while !cond(self) {
                rx.changed().await.unwrap();
            }
        })
        .await;
    }
}

/// The access token login `n` (from 1) gets: `ACCESS_TOKEN`, then `ACCESS_TOKEN-2`, `-3` …
pub fn login_access_token(n: usize) -> String {
    match n {
        0 | 1 => ACCESS_TOKEN.to_string(),
        n => format!("{ACCESS_TOKEN}-{n}"),
    }
}

fn refreshed_token(n: u32) -> String {
    format!("{ACCESS_TOKEN}-r{n}")
}

fn record(inner: &mut Inner, path: &str, body: Value) {
    inner.calls.push(Call {
        path: path.to_string(),
        body,
    });
}

fn form_step(flow_id: &str, step_id: &str, error: Option<&str>) -> Value {
    let errors = match error {
        Some(e) => json!({"base": e}),
        None => json!({}),
    };
    json!({"type": "form", "flow_id": flow_id, "handler": ["homeassistant", null], "step_id": step_id,
        "data_schema": [], "errors": errors})
}

async fn flow_start(State(fake): State<Shared>, Json(body): Json<Value>) -> Response {
    fake.with(|inner| {
        record(inner, "/auth/login_flow", body);
        if inner.script.unavailable > 0 {
            inner.script.unavailable -= 1;
            return (StatusCode::SERVICE_UNAVAILABLE, "503 Service Unavailable").into_response();
        }
        inner.next_flow += 1;
        let flow_id = format!("flow{:04}", inner.next_flow);
        inner.flows.push(flow_id.clone());
        let mut form = form_step(&flow_id, "init", None);
        if inner.script.huge_flow_reply {
            form["padding"] = json!("p".repeat(70 << 10));
        }
        Json(form).into_response()
    })
}

async fn flow_step(
    State(fake): State<Shared>,
    Path(id): Path<String>,
    Json(body): Json<Value>,
) -> Response {
    let gate = fake.with(|inner| {
        let gate = inner.script.flow_gate.clone();
        if gate.is_some() {
            inner.flow_steps_gated += 1;
        }
        gate
    });
    if let Some(gate) = gate {
        gate.notified().await;
    }
    fake.with(|inner| flow_step_in(inner, id, body))
}

fn flow_step_in(inner: &mut Inner, id: String, body: Value) -> Response {
    record(inner, "/auth/login_flow/{id}", body.clone());
    if !inner.flows.contains(&id) {
        return (
            StatusCode::NOT_FOUND,
            Json(json!({"message": "Invalid flow specified"})),
        )
            .into_response();
    }
    let done = json!({"type": "create_entry", "flow_id": id, "handler": ["homeassistant", null],
        "result": AUTH_CODE});
    let script = inner.script.clone();
    if let Some(code) = body.get("code").and_then(Value::as_str) {
        if script.forget_flows {
            inner.flows.retain(|f| f != &id);
            return (
                StatusCode::NOT_FOUND,
                Json(json!({"message": "Invalid flow specified"})),
            )
                .into_response();
        }
        if script.code_unavailable > 0 {
            inner.script.code_unavailable -= 1;
            return (StatusCode::SERVICE_UNAVAILABLE, "503 Service Unavailable").into_response();
        }
        return if code == script.code {
            inner.flows.retain(|f| f != &id);
            Json(done).into_response()
        } else {
            Json(form_step(&id, "mfa", Some("invalid_code"))).into_response()
        };
    }
    if let Some(reason) = script.abort_reason {
        inner.flows.retain(|f| f != &id);
        return Json(json!({"type": "abort", "flow_id": id, "reason": reason})).into_response();
    }
    if let Some(error) = script.form_error {
        return Json(form_step(&id, "init", Some(&error))).into_response();
    }
    let right = body.get("username").and_then(Value::as_str) == Some(&script.username)
        && body.get("password").and_then(Value::as_str) == Some(&script.password);
    if !right {
        return Json(form_step(&id, "init", Some("invalid_auth"))).into_response();
    }
    if script.two_factor {
        return Json(form_step(&id, "mfa", None)).into_response();
    }
    inner.flows.retain(|f| f != &id);
    Json(done).into_response()
}

async fn token(State(fake): State<Shared>, Form(form): Form<HashMap<String, String>>) -> Response {
    let gate = fake.with(|inner| {
        record(inner, "/auth/token", json!(form));
        inner.script.token_gate.clone()
    });
    if let Some(gate) = gate {
        gate.notified().await;
    }
    let (reply, refresh_gate) = fake.with(|inner| {
        let refresh_gate = match form.get("grant_type").map(String::as_str) {
            Some("refresh_token") => {
                inner.refresh_times.push(Instant::now());
                inner.script.refresh_gate.clone()
            }
            _ => None,
        };
        (token_answer(inner, &form), refresh_gate)
    });
    if let Some(gate) = refresh_gate {
        gate.notified().await;
    }
    reply
}

fn token_answer(inner: &mut Inner, form: &HashMap<String, String>) -> Response {
    {
        let field = |k: &str| form.get(k).map(String::as_str);
        match (field("grant_type"), field("code"), field("refresh_token")) {
            (Some("authorization_code"), Some(AUTH_CODE), _) => {
                let refresh = match inner.refresh_tokens.len() {
                    0 => REFRESH_TOKEN.to_string(),
                    n => format!("{REFRESH_TOKEN}-{}", n + 1),
                };
                inner.refresh_tokens.push(refresh.clone());
                let access = login_access_token(inner.refresh_tokens.len());
                if !inner.access_tokens.contains(&access) {
                    inner.access_tokens.push(access.clone());
                }
                Json(json!({"access_token": access, "refresh_token": refresh,
                    "token_type": "Bearer", "expires_in": EXPIRES_IN_S}))
                .into_response()
            }
            (Some("refresh_token"), _, Some(t))
                if (t == REFRESH_TOKEN || inner.refresh_tokens.iter().any(|r| r == t))
                    && !inner.revoked.iter().any(|r| r == t) =>
            {
                match inner.script.refresh_answers.pop_front() {
                    None | Some(RefreshAnswer::Ok) => {
                        inner.refreshes += 1;
                        let access = refreshed_token(inner.refreshes);
                        inner.access_tokens.push(access.clone());
                        Json(json!({"access_token": access, "token_type": "Bearer",
                            "expires_in": inner.script.refresh_expires_in}))
                        .into_response()
                    }
                    Some(RefreshAnswer::InvalidGrant) => (
                        StatusCode::BAD_REQUEST,
                        Json(json!({"error": "invalid_grant"})),
                    )
                        .into_response(),
                    Some(RefreshAnswer::AccessDenied) => (
                        StatusCode::FORBIDDEN,
                        Json(json!({"error": "access_denied"})),
                    )
                        .into_response(),
                    Some(RefreshAnswer::Huge) => Json(json!({"access_token": "x",
                        "expires_in": EXPIRES_IN_S, "padding": "p".repeat(70 << 10)}))
                    .into_response(),
                    Some(RefreshAnswer::Html403) => (
                        StatusCode::FORBIDDEN,
                        [("content-type", "text/html")],
                        "<html><body><h1>403 Forbidden</h1></body></html>",
                    )
                        .into_response(),
                }
            }
            _ => (
                StatusCode::BAD_REQUEST,
                Json(json!({"error": "invalid_grant"})),
            )
                .into_response(),
        }
    }
}

async fn revoke(State(fake): State<Shared>, Form(form): Form<HashMap<String, String>>) -> Response {
    fake.with(|inner| {
        record(inner, "/auth/revoke", json!(form));
        if inner.script.revoke_fails {
            return StatusCode::INTERNAL_SERVER_ERROR.into_response();
        }
        if let Some(t) = form.get("token") {
            inner.revoked.push(t.clone());
        }
        StatusCode::OK.into_response()
    })
}

fn bearer_ok(inner: &Inner, headers: &HeaderMap) -> bool {
    let header = headers.get("authorization").and_then(|v| v.to_str().ok());
    inner
        .access_tokens
        .iter()
        .any(|t| header == Some(&format!("Bearer {t}")))
}

async fn states(State(fake): State<Shared>, headers: HeaderMap) -> Response {
    let (ok, hang, gate, body) = fake.with(|inner| {
        record(inner, "/api/states", Value::Null);
        (
            bearer_ok(inner, &headers),
            inner.script.states_hang,
            inner.script.states_gate.clone(),
            inner.script.states.clone(),
        )
    });
    if hang {
        std::future::pending::<()>().await;
    }
    if let Some(gate) = gate {
        gate.notified().await;
    }
    if !ok {
        return StatusCode::UNAUTHORIZED.into_response();
    }
    Json(body).into_response()
}

async fn services(State(fake): State<Shared>, headers: HeaderMap) -> Response {
    let (ok, body) = fake.with(|inner| {
        record(inner, "/api/services", Value::Null);
        (bearer_ok(inner, &headers), inner.script.services.clone())
    });
    if !ok {
        return StatusCode::UNAUTHORIZED.into_response();
    }
    Json(body).into_response()
}

async fn service_call(
    State(fake): State<Shared>,
    Path((domain, service)): Path<(String, String)>,
    headers: HeaderMap,
    body: String,
) -> Response {
    fake.with(|inner| {
        let body = serde_json::from_str(&body).unwrap_or(Value::String(body));
        record(inner, &format!("/api/services/{domain}/{service}"), body);
        if !bearer_ok(inner, &headers) {
            return StatusCode::UNAUTHORIZED.into_response();
        }
        let status = StatusCode::from_u16(inner.script.service_status).unwrap();
        (status, inner.script.service_body.clone()).into_response()
    })
}

async fn websocket(State(fake): State<Shared>, uri: Uri, ws: WebSocketUpgrade) -> Response {
    fake.with(|inner| {
        record(inner, "/api/websocket", Value::Null);
        inner.ws.uris.push(uri.to_string());
    });
    ws.on_upgrade(move |socket| ws_session(fake, socket))
}

async fn send(socket: &mut WebSocket, v: Value) -> bool {
    socket
        .send(Message::Text(v.to_string().into()))
        .await
        .is_ok()
}

async fn next_text(socket: &mut WebSocket) -> Option<Value> {
    loop {
        match socket.recv().await? {
            Ok(Message::Text(t)) => return serde_json::from_str(t.as_str()).ok(),
            Ok(Message::Close(_)) | Err(_) => return None,
            Ok(_) => {}
        }
    }
}

async fn ws_session(fake: Shared, mut socket: WebSocket) {
    let (tx, mut rx) = mpsc::unbounded_channel();
    let gate = fake.with(|inner| {
        inner.ws.connects.push(Instant::now());
        inner.ctl = Some(tx.clone());
        inner.script.ws_gate.clone()
    });
    if let Some(gate) = gate {
        gate.notified().await;
    }
    ws_auth_and_serve(&fake, &mut socket, &mut rx).await;
    fake.with(|inner| {
        inner.ws.closed += 1;
        if inner.ctl.as_ref().is_some_and(|c| c.same_channel(&tx)) {
            inner.ctl = None;
        }
    });
}

async fn ws_auth_and_serve(
    fake: &Shared,
    socket: &mut WebSocket,
    rx: &mut mpsc::UnboundedReceiver<Ctl>,
) {
    if !send(
        socket,
        json!({"type": "auth_required", "ha_version": "2026.12.0"}),
    )
    .await
    {
        return;
    }
    let Some(auth) = next_text(socket).await else {
        return;
    };
    let ok = fake.with(|inner| {
        let token = auth["access_token"]
            .as_str()
            .unwrap_or_default()
            .to_string();
        let ok = auth["type"] == "auth"
            && inner.script.auth_invalid == 0
            && inner.access_tokens.contains(&token);
        inner.script.auth_invalid = inner.script.auth_invalid.saturating_sub(1);
        inner.ws.auths.push(token);
        ok
    });
    if !ok {
        send(
            socket,
            json!({"type": "auth_invalid", "message": "Invalid access token"}),
        )
        .await;
        return;
    }
    if !send(
        socket,
        json!({"type": "auth_ok", "ha_version": "2026.12.0"}),
    )
    .await
    {
        return;
    }
    let mut subs: Vec<(u64, Vec<String>)> = Vec::new();
    loop {
        tokio::select! {
            m = next_text(socket) => {
                let Some(m) = m else { return };
                let id = m["id"].as_u64().unwrap_or(0);
                match m["type"].as_str().unwrap_or_default() {
                    "subscribe_entities" => {
                        let ids: Vec<String> = m["entity_ids"].as_array().into_iter().flatten()
                            .filter_map(|v| v.as_str().map(String::from)).collect();
                        let initial = fake.with(|inner| {
                            inner.ws.subscriptions.push(ids.clone());
                            let added: serde_json::Map<String, Value> = ids.iter()
                                .filter_map(|e| inner.script.entities.get(e).map(|s| (e.clone(), s.clone())))
                                .collect();
                            added
                        });
                        subs.push((id, ids));
                        send(socket, json!({"id": id, "type": "result", "success": true, "result": null})).await;
                        send(socket, json!({"id": id, "type": "event", "event": {"a": initial}})).await;
                    }
                    "unsubscribe_events" => {
                        let sub = m["subscription"].as_u64().unwrap_or(0);
                        fake.with(|inner| inner.ws.unsubscribes.push(sub));
                        subs.retain(|(s, _)| *s != sub);
                        send(socket, json!({"id": id, "type": "result", "success": true, "result": null})).await;
                    }
                    "ping" => {
                        let answer = fake.with(|inner| {
                            inner.ws.pings += 1;
                            inner.script.answer_pings
                        });
                        if answer && send(socket, json!({"id": id, "type": "pong"})).await {
                            fake.with(|inner| inner.ws.pongs += 1);
                        }
                    }
                    _ => {}
                }
            }
            c = rx.recv() => match c {
                Some(Ctl::Change(entity, change)) => {
                    for (sub, ids) in &subs {
                        if ids.contains(&entity) {
                            let event = json!({"c": {entity.clone(): change.clone()}});
                            send(socket, json!({"id": sub, "type": "event", "event": event})).await;
                        }
                    }
                    // So a test can wait for the change to have gone out.
                    fake.with(|_| ());
                }
                Some(Ctl::Event(event)) => {
                    for (sub, _) in &subs {
                        send(socket, json!({"id": sub, "type": "event", "event": event.clone()})).await;
                    }
                    fake.with(|inner| inner.ws.events += 1);
                }
                Some(Ctl::Drop) | None => return,
            },
        }
    }
}

/// Lets a test wait out a stretch of real time (for "nothing happens" checks) while the tokio clock is frozen.
pub async fn real_wait(d: Duration) {
    let (tx, rx) = tokio::sync::oneshot::channel();
    std::thread::spawn(move || {
        std::thread::sleep(d);
        let _ = tx.send(());
    });
    let _ = rx.await;
}
