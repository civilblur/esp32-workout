//! Which MCP era a request speaks, decided per request (the spec's "dual-era server"), and each era's header and
//! version rules.

use super::rpc::{
    self, HEADER_MISMATCH, INVALID_PARAMS, LEGACY, META_CAPABILITIES, META_VERSION, MODERN,
    Message, SUPPORTED, UNSUPPORTED_VERSION,
};
use axum::http::HeaderMap;
use serde_json::{Value, json};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Era {
    /// 2026-07-28: per-request `_meta`, mirrored headers, no `initialize`.
    Modern,
    /// An `initialize`-based revision; the version is the header's (or, for `initialize`, the one answered).
    Legacy(&'static str),
}

/// A request the era's rules refuse: HTTP 400 with this JSON-RPC error.
#[derive(Debug, Clone, PartialEq)]
pub struct Refused {
    pub code: i64,
    pub message: String,
    pub data: Option<Value>,
}

fn refused(code: i64, message: impl Into<String>) -> Refused {
    Refused {
        code,
        message: message.into(),
        data: None,
    }
}

fn unsupported(requested: Option<&str>) -> Refused {
    Refused {
        code: UNSUPPORTED_VERSION,
        message: "Unsupported protocol version".into(),
        data: Some(json!({"supported": SUPPORTED, "requested": requested})),
    }
}

fn meta(msg: &Message) -> Option<&serde_json::Map<String, Value>> {
    msg.params().get("_meta").and_then(Value::as_object)
}

/// Modern when the request's `_meta` names a protocol version.
pub fn is_modern(msg: &Message) -> bool {
    meta(msg).is_some_and(|m| m.contains_key(META_VERSION))
}

fn header<'a>(headers: &'a HeaderMap, name: &str) -> Option<&'a str> {
    headers.get(name).and_then(|v| v.to_str().ok())
}

/// The 2026-07-28 rules, in order: the version in `_meta` is a string; the mirrored headers (`MCP-Protocol-Version`,
/// `Mcp-Method`, and `Mcp-Name` on `tools/call`) are there and equal the body (`-32020`); `clientCapabilities` is an
/// object (`-32602`); the version is the one served (`-32022`).
pub fn check_modern(headers: &HeaderMap, msg: &Message) -> Result<(), Refused> {
    let meta = meta(msg).cloned().unwrap_or_default();
    let Some(version) = meta.get(META_VERSION).and_then(Value::as_str) else {
        return Err(refused(
            INVALID_PARAMS,
            format!("Invalid params: _meta[\"{META_VERSION}\"] must be a string"),
        ));
    };
    let mismatch = |name: &str, body: &str| -> Result<(), Refused> {
        match header(headers, name).and_then(rpc::decode_header_value) {
            Some(h) if h == body => Ok(()),
            Some(h) => Err(refused(
                HEADER_MISMATCH,
                format!(
                    "Header mismatch: {name} header value '{h}' does not match body value '{body}'"
                ),
            )),
            None => Err(refused(
                HEADER_MISMATCH,
                format!("Header mismatch: the {name} header is missing or malformed"),
            )),
        }
    };
    mismatch("mcp-protocol-version", version)?;
    mismatch("mcp-method", msg.method())?;
    if msg.method() == "tools/call" {
        let name = msg
            .params()
            .get("name")
            .and_then(Value::as_str)
            .unwrap_or("");
        mismatch("mcp-name", name)?;
    }
    if !meta.get(META_CAPABILITIES).is_some_and(Value::is_object) {
        return Err(refused(
            INVALID_PARAMS,
            format!("Invalid params: _meta[\"{META_CAPABILITIES}\"] is required (an object)"),
        ));
    }
    if version != MODERN {
        return Err(unsupported(Some(version)));
    }
    Ok(())
}

/// The `initialize`-based rules: `initialize` and notifications need no header; every other request needs
/// `MCP-Protocol-Version` of a served legacy revision, else `-32022` (a missing header is not taken as 2025-03-26,
/// which is not served).
pub fn check_legacy(headers: &HeaderMap, msg: &Message) -> Result<Era, Refused> {
    if msg.method() == "initialize" {
        return Ok(Era::Legacy(negotiate(msg)));
    }
    let given = header(headers, "mcp-protocol-version");
    if let Message::Notification { .. } = msg {
        let v = given.and_then(|g| LEGACY.iter().find(|l| **l == g).copied());
        return Ok(Era::Legacy(v.unwrap_or(LEGACY[0])));
    }
    match given.and_then(|g| LEGACY.iter().find(|l| **l == g)) {
        Some(v) => Ok(Era::Legacy(v)),
        None => Err(unsupported(given)),
    }
}

/// `initialize`'s answer: the client's version when it is served, else the newest legacy one.
pub fn negotiate(msg: &Message) -> &'static str {
    let asked = msg.params().get("protocolVersion").and_then(Value::as_str);
    LEGACY
        .iter()
        .find(|l| Some(**l) == asked)
        .copied()
        .unwrap_or(LEGACY[0])
}
