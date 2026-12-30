//! The MCP endpoint (GLOSSARY "MCP endpoint"; spec "MCP endpoint"): `POST /mcp`, stateless, for both MCP eras
//! (2026-07-28 per-request `_meta`; 2025-11-25 and 2025-06-18 `initialize`), JSON replies only, reached only with an
//! MCP token. Its own router and state: it can reach the MCP tokens, training and stats, and nothing else.

pub mod era;
pub mod rpc;
pub mod tools;

use crate::slices::mcp_access::{McpAccess, McpAuth};
use crate::slices::stats::Stats;
use crate::slices::training::Training;
use axum::Json;
use axum::Router;
use axum::extract::{Request, State};
use axum::http::{HeaderMap, HeaderValue, StatusCode, header};
use axum::response::{IntoResponse, Response};
use axum::routing::post;
use era::Era;
use rpc::Message;
use serde_json::{Value, json};
use std::sync::Arc;

/// The most a `/mcp` body may hold.
pub const MAX_BODY_BYTES: usize = 65_536;

/// What an assistant is told about this server (`server/discover`, `initialize`).
pub const INSTRUCTIONS: &str = "Ids are 32 hex characters. Weights are grams. Read a record before you change it and \
pass its change_no as base_change_no. Make a request_id that is unique for every new set, exercise or routine (for \
example the date, the time and the exercise), and send the same one again only when you retry the same call within \
15 minutes. A session starts with its first logged set and ends when no set was logged for the session gap \
(get_settings, session_gap_min; 120 minutes by default); there is no start or end.";

/// The server's name in `serverInfo`.
pub const SERVER_NAME: &str = "sibyl-workoutd";

/// The MCP endpoint's state: the slices it may use, nothing more (no `AppState`).
#[derive(Clone)]
pub struct McpState {
    pub access: Arc<McpAccess>,
    pub training: Arc<Training>,
    pub stats: Arc<Stats>,
}

/// `/mcp` with its own state: POST, and 405 for every other method in the API's error shape.
pub fn routes(state: McpState) -> Router {
    Router::new()
        .route("/mcp", post(handle))
        .method_not_allowed_fallback(method_not_allowed)
        .with_state(state)
}

/// The API's error body: `{"error": code, "detail": …}`.
fn api_error(status: StatusCode, code: &str, detail: &str) -> Response {
    (status, Json(json!({"error": code, "detail": detail}))).into_response()
}

async fn method_not_allowed() -> Response {
    api_error(
        StatusCode::METHOD_NOT_ALLOWED,
        "method_not_allowed",
        "method not allowed on this path: /mcp takes POST",
    )
}

fn unauthorized() -> Response {
    let mut r = api_error(
        StatusCode::UNAUTHORIZED,
        "unauthorized",
        "send Authorization: Bearer <MCP token>; make one in the web app's Settings",
    );
    r.headers_mut()
        .insert(header::WWW_AUTHENTICATE, HeaderValue::from_static("Bearer"));
    r
}

fn json_reply(status: StatusCode, body: Value) -> Response {
    (status, Json(body)).into_response()
}

/// `Authorization: Bearer <token>`, the scheme in any case (RFC 9110).
fn bearer(headers: &HeaderMap) -> Option<&str> {
    let value = headers.get(header::AUTHORIZATION)?.to_str().ok()?;
    let (scheme, token) = value.split_once(' ')?;
    scheme.eq_ignore_ascii_case("bearer").then(|| token.trim())
}

fn is_json(headers: &HeaderMap) -> bool {
    headers
        .get(header::CONTENT_TYPE)
        .and_then(|v| v.to_str().ok())
        .and_then(|v| v.split(';').next())
        .is_some_and(|t| t.trim().eq_ignore_ascii_case("application/json"))
}

/// The checks in the spec's order: `Origin` (403), the MCP token (401), JSON (415), the size (413), the message
/// (400), then the era's rules and the method.
async fn handle(State(state): State<McpState>, req: Request) -> Response {
    let headers = req.headers().clone();
    if headers.contains_key(header::ORIGIN) {
        return json_reply(
            StatusCode::FORBIDDEN,
            rpc::error_without_id(
                rpc::INVALID_REQUEST,
                "Forbidden: /mcp takes no request that carries Origin",
            ),
        );
    }
    let who = match bearer(&headers).map(|t| state.access.authenticate(t)) {
        Some(Ok(Some(who))) => who,
        Some(Err(e)) => {
            eprintln!("internal error: {e}");
            return api_error(
                StatusCode::INTERNAL_SERVER_ERROR,
                "internal",
                "internal error",
            );
        }
        _ => return unauthorized(),
    };
    if !is_json(&headers) {
        return api_error(
            StatusCode::UNSUPPORTED_MEDIA_TYPE,
            "not_json",
            "send the body as application/json",
        );
    }
    let Ok(body) = axum::body::to_bytes(req.into_body(), MAX_BODY_BYTES).await else {
        return api_error(
            StatusCode::PAYLOAD_TOO_LARGE,
            "too_large",
            "the body is over 64 KiB",
        );
    };
    let msg = match rpc::parse(&body) {
        Ok(m) => m,
        Err(f) => {
            log(&who, "(unparsed)", &f.code.to_string());
            return json_reply(
                StatusCode::BAD_REQUEST,
                rpc::error(&f.id, f.code, &f.message, None),
            );
        }
    };
    let (reply, outcome) = answer(&state, &who, &headers, &msg);
    let what = match msg.method() {
        "tools/call" => msg
            .params()
            .get("name")
            .and_then(Value::as_str)
            .unwrap_or("tools/call"),
        m => m,
    };
    log(&who, what, &outcome);
    reply
}

/// `mcp: <method or tool> by token <id>: ok|<code>`: never the arguments, never the token.
fn log(who: &McpAuth, what: &str, outcome: &str) {
    let what: String = what.chars().filter(|c| !c.is_control()).take(64).collect();
    eprintln!("mcp: {what} by token {}: {outcome}", who.token_id());
}

/// The result every modern reply carries: `resultType`, `_meta.serverInfo`, and on cacheable results `ttlMs` and
/// `cacheScope`.
fn modern(mut result: Value, cacheable: bool) -> Value {
    if let Value::Object(m) = &mut result {
        m.insert("resultType".into(), json!("complete"));
        m.insert(
            "_meta".into(),
            json!({ rpc::META_SERVER_INFO: server_info() }),
        );
        if cacheable {
            m.insert("ttlMs".into(), json!(3_600_000));
            m.insert("cacheScope".into(), json!("private"));
        }
    }
    result
}

fn server_info() -> Value {
    json!({"name": SERVER_NAME, "version": env!("CARGO_PKG_VERSION")})
}

/// The reply and the word logged for it.
fn answer(
    state: &McpState,
    who: &McpAuth,
    headers: &HeaderMap,
    msg: &Message,
) -> (Response, String) {
    let modern_era = era::is_modern(msg);
    let checked = if modern_era {
        era::check_modern(headers, msg).map(|()| Era::Modern)
    } else {
        era::check_legacy(headers, msg)
    };
    let id = match msg {
        Message::Request { id, .. } => id.clone(),
        Message::Notification { .. } => Value::Null,
    };
    let era = match checked {
        Ok(era) => era,
        Err(r) => {
            return (
                json_reply(
                    StatusCode::BAD_REQUEST,
                    rpc::error(&id, r.code, &r.message, r.data),
                ),
                r.code.to_string(),
            );
        }
    };
    let Message::Request { method, params, .. } = msg else {
        return (StatusCode::ACCEPTED.into_response(), "ok".into());
    };
    let ok = |result: Value| {
        (
            json_reply(StatusCode::OK, rpc::result(&id, result)),
            "ok".to_string(),
        )
    };
    let not_found = |status: StatusCode| {
        (
            json_reply(
                status,
                rpc::error(
                    &id,
                    rpc::METHOD_NOT_FOUND,
                    &format!("Method not found: {method}"),
                    None,
                ),
            ),
            rpc::METHOD_NOT_FOUND.to_string(),
        )
    };
    match (era, method.as_str()) {
        (Era::Modern, "server/discover") => ok(modern(
            json!({
                "supportedVersions": rpc::SUPPORTED,
                "capabilities": {"tools": {}},
                "instructions": INSTRUCTIONS,
            }),
            true,
        )),
        (Era::Legacy(v), "initialize") => ok(json!({
            "protocolVersion": v,
            "capabilities": {"tools": {"listChanged": false}},
            "serverInfo": server_info(),
            "instructions": INSTRUCTIONS,
        })),
        (Era::Legacy(_), "ping") => ok(json!({})),
        (era, "tools/list") => {
            let result = json!({ "tools": tools::list() });
            ok(if era == Era::Modern {
                modern(result, true)
            } else {
                result
            })
        }
        (era, "tools/call") => {
            let name = params.get("name").and_then(Value::as_str).unwrap_or("");
            let args = params.get("arguments").cloned().unwrap_or(json!({}));
            match tools::call(state, who, name, args) {
                Ok(result) => {
                    let outcome = tool_outcome(&result);
                    let result = if era == Era::Modern {
                        modern(result, false)
                    } else {
                        result
                    };
                    (
                        json_reply(StatusCode::OK, rpc::result(&id, result)),
                        outcome,
                    )
                }
                Err(tools::ToolFault::Refused {
                    code,
                    detail,
                    field,
                }) => {
                    let result = tools::refusal(code, &detail, field.as_deref());
                    let result = if era == Era::Modern {
                        modern(result, false)
                    } else {
                        result
                    };
                    (
                        json_reply(StatusCode::OK, rpc::result(&id, result)),
                        code.to_string(),
                    )
                }
                Err(tools::ToolFault::UnknownTool) => (
                    json_reply(
                        StatusCode::OK,
                        rpc::error(
                            &id,
                            rpc::INVALID_PARAMS,
                            &format!("Unknown tool: {name}"),
                            None,
                        ),
                    ),
                    rpc::INVALID_PARAMS.to_string(),
                ),
            }
        }
        (Era::Modern, _) => not_found(StatusCode::NOT_FOUND),
        (Era::Legacy(_), _) => not_found(StatusCode::OK),
    }
}

/// `ok`, or a tool error's code.
fn tool_outcome(result: &Value) -> String {
    if result.get("isError") == Some(&Value::Bool(true)) {
        result["structuredContent"]["error"]
            .as_str()
            .unwrap_or("error")
            .to_string()
    } else {
        "ok".into()
    }
}
