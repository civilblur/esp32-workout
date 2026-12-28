//! Home Assistant's WebSocket messages (`/api/websocket`), by NERV OS's `ws_protocol` rules (ported, not copied). The
//! access token travels only in the `auth` message, never in the URL.

use crate::ha::secret::Secret;
use serde_json::{Value, json};

/// `http(s)://host:port/base` → `ws(s)://host:port/base/api/websocket`. `None` for any other scheme.
pub fn websocket_url(ha_url: &str) -> Option<String> {
    let (scheme, rest) = ha_url.split_once("://")?;
    let ws = match scheme {
        "http" => "ws",
        "https" => "wss",
        _ => return None,
    };
    Some(format!("{ws}://{rest}/api/websocket"))
}

/// The `auth` message. Its text holds the token: it goes to the socket and nowhere else.
pub fn auth(access_token: &Secret) -> String {
    json!({"type": "auth", "access_token": access_token.expose()}).to_string()
}

pub fn subscribe_entities(id: u64, entity_ids: &[&str]) -> String {
    json!({"id": id, "type": "subscribe_entities", "entity_ids": entity_ids}).to_string()
}

pub fn unsubscribe(id: u64, subscription: u64) -> String {
    json!({"id": id, "type": "unsubscribe_events", "subscription": subscription}).to_string()
}

pub fn ping(id: u64) -> String {
    json!({"id": id, "type": "ping"}).to_string()
}

/// One message from Home Assistant, by its `type`.
#[derive(Debug, Clone, PartialEq)]
pub enum Incoming {
    AuthRequired,
    AuthOk,
    AuthInvalid,
    Result { id: u64, success: bool },
    Event { id: u64, event: Value },
    Pong { id: u64 },
    Other,
}

/// `None` for text that isn't a JSON object with a `type`.
pub fn parse(text: &str) -> Option<Incoming> {
    let v: Value = serde_json::from_str(text).ok()?;
    let id = v.get("id").and_then(Value::as_u64).unwrap_or(0);
    Some(match v.get("type")?.as_str()? {
        "auth_required" => Incoming::AuthRequired,
        "auth_ok" => Incoming::AuthOk,
        "auth_invalid" => Incoming::AuthInvalid,
        "result" => Incoming::Result {
            id,
            success: v.get("success").and_then(Value::as_bool) == Some(true),
        },
        "event" => Incoming::Event {
            id,
            event: v.get("event").cloned().unwrap_or(Value::Null),
        },
        "pong" => Incoming::Pong { id },
        _ => Incoming::Other,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn websocket_urls() {
        assert_eq!(
            websocket_url("http://h:8123").as_deref(),
            Some("ws://h:8123/api/websocket")
        );
        assert_eq!(
            websocket_url("https://ha.example/base").as_deref(),
            Some("wss://ha.example/base/api/websocket")
        );
        assert_eq!(websocket_url("ftp://h"), None);
    }

    #[test]
    fn messages() {
        assert_eq!(
            parse(r#"{"type":"auth_required","ha_version":"1"}"#),
            Some(Incoming::AuthRequired)
        );
        assert_eq!(
            parse(r#"{"id":3,"type":"result","success":true,"result":null}"#),
            Some(Incoming::Result {
                id: 3,
                success: true
            })
        );
        assert_eq!(
            parse(r#"{"id":4,"type":"pong"}"#),
            Some(Incoming::Pong { id: 4 })
        );
        assert_eq!(parse("[1]"), None);
        assert_eq!(parse("not json"), None);
        let sub: Value = serde_json::from_str(&subscribe_entities(1, &["media_player.a"])).unwrap();
        assert_eq!(sub["entity_ids"], json!(["media_player.a"]));
    }
}
