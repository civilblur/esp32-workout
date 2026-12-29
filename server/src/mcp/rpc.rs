//! JSON-RPC 2.0 as MCP uses it over HTTP (spec "Transport"): parsing one message, the reply shapes, and the
//! `=?base64?…?=` header values. Hand-rolled: about fifteen methods and error cases, JSON replies only.

use serde_json::{Map, Value, json};

/// The modern revision: no `initialize`, per-request `_meta`.
pub const MODERN: &str = "2026-07-28";
/// The `initialize`-based revisions served. `2025-03-26` is not.
pub const LEGACY: [&str; 2] = ["2025-11-25", "2025-06-18"];
/// The versions an error names as supported, newest first.
pub const SUPPORTED: [&str; 3] = [MODERN, LEGACY[0], LEGACY[1]];

pub const PARSE_ERROR: i64 = -32700;
pub const INVALID_REQUEST: i64 = -32600;
pub const METHOD_NOT_FOUND: i64 = -32601;
pub const INVALID_PARAMS: i64 = -32602;
/// 2026-07-28 `HeaderMismatch`.
pub const HEADER_MISMATCH: i64 = -32020;
/// 2026-07-28 `UnsupportedProtocolVersion`.
pub const UNSUPPORTED_VERSION: i64 = -32022;

/// The request `_meta` keys of 2026-07-28.
pub const META_VERSION: &str = "io.modelcontextprotocol/protocolVersion";
pub const META_CAPABILITIES: &str = "io.modelcontextprotocol/clientCapabilities";
pub const META_SERVER_INFO: &str = "io.modelcontextprotocol/serverInfo";

#[derive(Debug, Clone, PartialEq)]
pub enum Message {
    Request {
        id: Value,
        method: String,
        params: Map<String, Value>,
    },
    Notification {
        method: String,
        params: Map<String, Value>,
    },
}

impl Message {
    pub fn method(&self) -> &str {
        match self {
            Message::Request { method, .. } | Message::Notification { method, .. } => method,
        }
    }
    pub fn params(&self) -> &Map<String, Value> {
        match self {
            Message::Request { params, .. } | Message::Notification { params, .. } => params,
        }
    }
}

/// A body that is no single JSON-RPC request or notification: `code` with the `id` when it could be read.
#[derive(Debug, Clone, PartialEq)]
pub struct RpcFault {
    pub code: i64,
    pub message: String,
    pub id: Value,
}

fn fault(code: i64, message: &str, id: Value) -> RpcFault {
    RpcFault {
        code,
        message: message.to_string(),
        id,
    }
}

/// One message: not JSON is `-32700` (id null); a batch, a null or non-scalar id, no `"jsonrpc": "2.0"`, no method,
/// or `params` that is not an object is `-32600`.
pub fn parse(body: &[u8]) -> Result<Message, RpcFault> {
    let v: Value = serde_json::from_slice(body).map_err(|_| {
        fault(
            PARSE_ERROR,
            "Parse error: the body is not JSON",
            Value::Null,
        )
    })?;
    let Value::Object(mut m) = v else {
        return Err(fault(
            INVALID_REQUEST,
            "Invalid request: send one JSON-RPC object (no batches)",
            Value::Null,
        ));
    };
    let id = m.remove("id");
    let id_for_errors = match &id {
        Some(v @ (Value::String(_) | Value::Number(_))) => v.clone(),
        _ => Value::Null,
    };
    if m.get("jsonrpc") != Some(&json!("2.0")) {
        return Err(fault(
            INVALID_REQUEST,
            "Invalid request: \"jsonrpc\" must be \"2.0\"",
            id_for_errors,
        ));
    }
    let Some(Value::String(method)) = m.remove("method") else {
        return Err(fault(
            INVALID_REQUEST,
            "Invalid request: no method",
            id_for_errors,
        ));
    };
    let params = match m.remove("params") {
        None => Map::new(),
        Some(Value::Object(p)) => p,
        Some(_) => {
            return Err(fault(
                INVALID_REQUEST,
                "Invalid request: params must be an object",
                id_for_errors,
            ));
        }
    };
    match id {
        None => Ok(Message::Notification { method, params }),
        Some(id @ (Value::String(_) | Value::Number(_))) => {
            Ok(Message::Request { id, method, params })
        }
        Some(_) => Err(fault(
            INVALID_REQUEST,
            "Invalid request: id must be a string or a number, not null",
            Value::Null,
        )),
    }
}

pub fn result(id: &Value, result: Value) -> Value {
    json!({"jsonrpc": "2.0", "id": id, "result": result})
}

pub fn error(id: &Value, code: i64, message: &str, data: Option<Value>) -> Value {
    let mut e = json!({"code": code, "message": message});
    if let Some(d) = data {
        e["data"] = d;
    }
    json!({"jsonrpc": "2.0", "id": id, "error": e})
}

/// An error that answers no request (`Origin` refused): no `id`.
pub fn error_without_id(code: i64, message: &str) -> Value {
    json!({"jsonrpc": "2.0", "error": {"code": code, "message": message}})
}

/// A header value as the body holds it: plain printable ASCII as it is, or the `=?base64?…?=` sentinel decoded
/// (standard alphabet, padded) to UTF-8. None for a control character, a broken sentinel or bytes that are not
/// UTF-8.
pub fn decode_header_value(v: &str) -> Option<String> {
    if let Some(inner) = v
        .strip_prefix("=?base64?")
        .and_then(|r| r.strip_suffix("?="))
    {
        return String::from_utf8(base64_decode(inner)?).ok();
    }
    (v.bytes().all(|b| (0x20..0x7f).contains(&b))).then(|| v.to_string())
}

fn base64_decode(s: &str) -> Option<Vec<u8>> {
    let s = s.as_bytes();
    if !s.len().is_multiple_of(4) {
        return None;
    }
    let value = |c: u8| -> Option<u32> {
        Some(match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            _ => return None,
        } as u32)
    };
    let mut out = Vec::with_capacity(s.len() / 4 * 3);
    for (n, chunk) in s.chunks(4).enumerate() {
        let last = n == s.len() / 4 - 1;
        let pad = chunk.iter().rev().take_while(|c| **c == b'=').count();
        if pad > 2 || (pad > 0 && !last) {
            return None;
        }
        let mut bits = 0u32;
        for (i, c) in chunk.iter().enumerate() {
            let v = if i >= 4 - pad { 0 } else { value(*c)? };
            bits = bits << 6 | v;
        }
        let bytes = [(bits >> 16) as u8, (bits >> 8) as u8, bits as u8];
        out.extend_from_slice(&bytes[..3 - pad]);
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_reads_requests_and_notifications() {
        let m =
            parse(br#"{"jsonrpc":"2.0","id":7,"method":"tools/list","params":{"a":1}}"#).unwrap();
        assert_eq!(m.method(), "tools/list");
        assert!(matches!(m, Message::Request { ref id, .. } if *id == json!(7)));
        let n = parse(br#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#).unwrap();
        assert!(matches!(n, Message::Notification { .. }));
    }

    #[test]
    fn parse_refuses_what_is_no_single_request() {
        assert_eq!(parse(b"{nope").unwrap_err().code, PARSE_ERROR);
        for body in [
            r#"[{"jsonrpc":"2.0","id":1,"method":"ping"}]"#,
            r#"{"jsonrpc":"2.0","id":null,"method":"ping"}"#,
            r#"{"id":1,"method":"ping"}"#,
            r#"{"jsonrpc":"1.0","id":1,"method":"ping"}"#,
            r#"{"jsonrpc":"2.0","id":1,"method":"ping","params":[1]}"#,
            r#"{"jsonrpc":"2.0","id":1}"#,
            r#"{"jsonrpc":"2.0","id":{"x":1},"method":"ping"}"#,
        ] {
            assert_eq!(
                parse(body.as_bytes()).unwrap_err().code,
                INVALID_REQUEST,
                "{body}"
            );
        }
        // The id is kept for the error when it could be read.
        assert_eq!(
            parse(br#"{"jsonrpc":"2.0","id":"a","method":"x","params":3}"#)
                .unwrap_err()
                .id,
            json!("a")
        );
    }

    #[test]
    fn header_values_plain_and_base64() {
        assert_eq!(
            decode_header_value("get_weather").as_deref(),
            Some("get_weather")
        );
        assert_eq!(
            decode_header_value("=?base64?SGVsbG8sIOS4lueVjA==?=").as_deref(),
            Some("Hello, 世界")
        );
        assert_eq!(
            decode_header_value("=?base64?IHBhZGRlZCA=?=").as_deref(),
            Some(" padded ")
        );
        assert_eq!(
            decode_header_value("=?base64?PT9iYXNlNjQ/bGl0ZXJhbD89?=").as_deref(),
            Some("=?base64?literal?=")
        );
        assert_eq!(
            decode_header_value("=?base64?bG9nX3NldA==?=").as_deref(),
            Some("log_set")
        );
        for bad in [
            "=?base64?abc?=",
            "=?base64?a===?=",
            "=?base64?ab!=?=",
            "tab\there",
            "é",
        ] {
            assert_eq!(decode_header_value(bad), None, "{bad:?}");
        }
    }
}
