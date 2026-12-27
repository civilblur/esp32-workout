//! A fake Home Assistant on 127.0.0.1 for the server's Home Assistant tests: the login flow, the token endpoint and
//! revocation, scripted per test through `FakeHa::script`, recording every call. `/api/states`, `/api/services` and
//! `/api/websocket` are minimal for now (later tasks grow them).

use axum::extract::{Path, State};
use axum::http::{HeaderMap, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post};
use axum::{Form, Json, Router};
use serde_json::{Value, json};
use std::collections::HashMap;
use std::sync::{Arc, Mutex};

pub const USERNAME: &str = "fake-user";
pub const PASSWORD: &str = "fake-password-5d1e8b";
pub const CODE: &str = "246810";
pub const ACCESS_TOKEN: &str = "fake-access-token-91c4f2";
pub const REFRESH_TOKEN: &str = "fake-refresh-token-a7e3d0";
pub const AUTH_CODE: &str = "fake-auth-code-3b6f19";
pub const EXPIRES_IN_S: i64 = 1800;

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
    /// `POST /auth/revoke` answers 500.
    pub revoke_fails: bool,
    /// The next this many code steps answer 503 (Home Assistant away for a moment; the flow stays open).
    pub code_unavailable: u32,
    /// The code step answers 404, as a Home Assistant that forgot the flow (restarted, or its own timeout).
    pub forget_flows: bool,
    /// `POST /auth/token` answers after this long.
    pub token_delay_ms: u64,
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
            revoke_fails: false,
            code_unavailable: 0,
            forget_flows: false,
            token_delay_ms: 0,
        }
    }
}

/// One request the fake got: its path and its body (JSON text, or the form as JSON).
#[derive(Debug, Clone)]
pub struct Call {
    pub path: String,
    pub body: Value,
}

#[derive(Default)]
struct Inner {
    script: Script,
    calls: Vec<Call>,
    flows: Vec<String>,
    next_flow: u32,
    /// The refresh tokens handed out, in order: `REFRESH_TOKEN`, then `REFRESH_TOKEN-2`, `-3` …
    refresh_tokens: Vec<String>,
}

#[derive(Clone)]
pub struct FakeHa {
    /// `http://127.0.0.1:<port>`
    pub url: String,
    inner: Arc<Mutex<Inner>>,
}

impl FakeHa {
    pub async fn start(script: Script) -> FakeHa {
        let inner = Arc::new(Mutex::new(Inner {
            script,
            ..Inner::default()
        }));
        let app = Router::new()
            .route("/auth/login_flow", post(flow_start))
            .route("/auth/login_flow/{id}", post(flow_step))
            .route("/auth/token", post(token))
            .route("/auth/revoke", post(revoke))
            .route("/api/states", get(states))
            .route("/api/services", get(services))
            .route("/api/websocket", get(websocket))
            .with_state(inner.clone());
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let addr = listener.local_addr().unwrap();
        tokio::spawn(async move { axum::serve(listener, app).await.unwrap() });
        FakeHa {
            url: format!("http://{addr}"),
            inner,
        }
    }

    pub fn script(&self, change: impl FnOnce(&mut Script)) {
        change(&mut self.inner.lock().unwrap().script);
    }

    pub fn calls(&self) -> Vec<Call> {
        self.inner.lock().unwrap().calls.clone()
    }

    /// The refresh tokens handed out so far, in order.
    pub fn refresh_tokens(&self) -> Vec<String> {
        self.inner.lock().unwrap().refresh_tokens.clone()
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
}

type Shared = Arc<Mutex<Inner>>;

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

async fn flow_start(State(inner): State<Shared>, Json(body): Json<Value>) -> Response {
    let mut inner = inner.lock().unwrap();
    record(&mut inner, "/auth/login_flow", body);
    if inner.script.unavailable > 0 {
        inner.script.unavailable -= 1;
        return (StatusCode::SERVICE_UNAVAILABLE, "503 Service Unavailable").into_response();
    }
    inner.next_flow += 1;
    let flow_id = format!("flow{:04}", inner.next_flow);
    inner.flows.push(flow_id.clone());
    Json(form_step(&flow_id, "init", None)).into_response()
}

async fn flow_step(
    State(inner): State<Shared>,
    Path(id): Path<String>,
    Json(body): Json<Value>,
) -> Response {
    let mut inner = inner.lock().unwrap();
    record(&mut inner, "/auth/login_flow/{id}", body.clone());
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

async fn token(State(inner): State<Shared>, Form(form): Form<HashMap<String, String>>) -> Response {
    let delay = {
        let mut inner = inner.lock().unwrap();
        record(&mut inner, "/auth/token", json!(form));
        inner.script.token_delay_ms
    };
    if delay > 0 {
        tokio::time::sleep(std::time::Duration::from_millis(delay)).await;
    }
    let mut inner = inner.lock().unwrap();
    let field = |k: &str| form.get(k).map(String::as_str);
    match (field("grant_type"), field("code"), field("refresh_token")) {
        (Some("authorization_code"), Some(AUTH_CODE), _) => {
            let refresh = match inner.refresh_tokens.len() {
                0 => REFRESH_TOKEN.to_string(),
                n => format!("{REFRESH_TOKEN}-{}", n + 1),
            };
            inner.refresh_tokens.push(refresh.clone());
            Json(
                json!({"access_token": ACCESS_TOKEN, "refresh_token": refresh,
                "token_type": "Bearer", "expires_in": EXPIRES_IN_S}),
            )
            .into_response()
        }
        (Some("refresh_token"), _, Some(t)) if inner.refresh_tokens.iter().any(|r| r == t) => {
            Json(json!({"access_token": ACCESS_TOKEN, "token_type": "Bearer",
                "expires_in": EXPIRES_IN_S}))
            .into_response()
        }
        _ => (
            StatusCode::BAD_REQUEST,
            Json(json!({"error": "invalid_grant"})),
        )
            .into_response(),
    }
}

async fn revoke(
    State(inner): State<Shared>,
    Form(form): Form<HashMap<String, String>>,
) -> Response {
    let mut inner = inner.lock().unwrap();
    record(&mut inner, "/auth/revoke", json!(form));
    if inner.script.revoke_fails {
        return StatusCode::INTERNAL_SERVER_ERROR.into_response();
    }
    StatusCode::OK.into_response()
}

fn bearer_ok(headers: &HeaderMap) -> bool {
    headers.get("authorization").and_then(|v| v.to_str().ok())
        == Some(&format!("Bearer {ACCESS_TOKEN}"))
}

async fn states(State(inner): State<Shared>, headers: HeaderMap) -> Response {
    record(&mut inner.lock().unwrap(), "/api/states", Value::Null);
    if !bearer_ok(&headers) {
        return StatusCode::UNAUTHORIZED.into_response();
    }
    Json(json!([])).into_response()
}

async fn services(State(inner): State<Shared>, headers: HeaderMap) -> Response {
    record(&mut inner.lock().unwrap(), "/api/services", Value::Null);
    if !bearer_ok(&headers) {
        return StatusCode::UNAUTHORIZED.into_response();
    }
    Json(json!([])).into_response()
}

/// Not built yet (Task 6e-3 adds the socket).
async fn websocket(State(inner): State<Shared>) -> Response {
    record(&mut inner.lock().unwrap(), "/api/websocket", Value::Null);
    StatusCode::NOT_IMPLEMENTED.into_response()
}
