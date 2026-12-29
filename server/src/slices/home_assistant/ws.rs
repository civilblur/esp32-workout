//! Home Assistant's WebSocket (`/api/websocket`), by NERV OS's `ws_protocol` rules (ported, not copied): the
//! messages, opening and authenticating a socket, and one live socket's subscription and ping state. The access token
//! travels only in the `auth` message, never in the URL. The connection task (`client.rs`) decides what to do.

use crate::slices::home_assistant::address::{self, AddressPolicy, ResolveError, literal_ip};
use crate::slices::home_assistant::entities::EntityTable;
use crate::slices::home_assistant::log;
use crate::slices::home_assistant::login::REQUEST_TIMEOUT;
use crate::slices::home_assistant::secret::Secret;
use crate::slices::home_assistant::session_file::HaSessionFile;
use futures_util::{SinkExt, StreamExt};
use serde_json::{Value, json};
use std::net::SocketAddr;
use std::time::Duration;
use tokio::net::TcpStream;
use tokio::time::{Instant, timeout};
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::tungstenite::protocol::WebSocketConfig;
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream};

pub const PING_EVERY: Duration = Duration::from_secs(30);
pub const PONG_WITHIN: Duration = Duration::from_secs(10);
/// One subscription's message: a media player's state is a few KB.
const MAX_MESSAGE_BYTES: usize = 1 << 20;

pub(crate) type Socket = WebSocketStream<MaybeTlsStream<TcpStream>>;

pub(crate) enum OpenError {
    Unreachable,
    AuthInvalid,
    /// The host is, or resolves to, an address Home Assistant can't be at (`address.rs`): nothing was sent.
    NotAllowed,
}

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

/// One live socket: its message ids, the subscription, the watched entity's table and the ping state.
pub(crate) struct Live {
    pub(crate) socket: Socket,
    pub(crate) last_id: u64,
    pub(crate) subscription: Option<u64>,
    pub(crate) watched: Vec<String>,
    pub(crate) table: EntityTable,
    pub(crate) next_ping: Instant,
    /// The ping waiting for its pong, and by when.
    pub(crate) pong: Option<(u64, Instant)>,
}

impl Live {
    pub(crate) fn new(socket: Socket) -> Live {
        Live {
            socket,
            last_id: 0,
            subscription: None,
            watched: Vec::new(),
            table: EntityTable::watching(Vec::new()),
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

    /// Unsubscribes the old entities (if any), then subscribes `watched` (if any) in one subscription. A new
    /// subscription starts a new table, so its first states go out.
    pub(crate) async fn watch(&mut self, watched: Vec<String>) -> Result<(), ()> {
        if let Some(old) = self.subscription.take() {
            let id = self.next_id();
            self.send(unsubscribe(id, old)).await?;
        }
        self.table = EntityTable::watching(watched.clone());
        self.watched = watched;
        if self.watched.is_empty() {
            log::line("nothing to watch");
            return Ok(());
        }
        let id = self.next_id();
        let ids = self.watched.join(", ");
        let text = {
            let watched: Vec<&str> = self.watched.iter().map(String::as_str).collect();
            subscribe_entities(id, &watched)
        };
        self.send(text).await?;
        self.subscription = Some(id);
        log::line(&format!("watching {ids}"));
        Ok(())
    }

    pub(crate) async fn ping(&mut self) -> Result<(), ()> {
        let id = self.next_id();
        self.send(ping(id)).await?;
        let now = Instant::now();
        self.pong = Some((id, now + PONG_WITHIN));
        self.next_ping = now + PING_EVERY;
        Ok(())
    }

    pub(crate) async fn close(mut self) {
        let _ = timeout(Duration::from_secs(1), self.socket.close(None)).await;
    }
}

/// Opens the socket and authenticates: `auth_required` → `auth` → `auth_ok` / `auth_invalid`, each step within the
/// request timeout. The host is checked as the HTTP client checks it (`address.rs`), and the socket goes to an address
/// that was checked.
pub(crate) async fn open(
    session: &HaSessionFile,
    addresses: AddressPolicy,
) -> Result<Socket, OpenError> {
    let Some(url) = websocket_url(&session.url) else {
        return Err(OpenError::Unreachable);
    };
    let mut socket = match timeout(REQUEST_TIMEOUT, connect(&url, addresses)).await {
        Ok(Ok(socket)) => socket,
        Ok(Err(e)) => return Err(e),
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
        .send(Message::Text(auth(&session.access_token).into()))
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

/// Resolves the host through the address check, connects a TCP stream to the first checked address that answers, and
/// opens the WebSocket on it: TLS and its server name use the URL's own host, and tokio-tungstenite never resolves
/// the name itself.
async fn connect(url: &str, addresses: AddressPolicy) -> Result<Socket, OpenError> {
    let parsed = reqwest::Url::parse(url).map_err(|_| OpenError::Unreachable)?;
    let (Some(host), Some(port)) = (parsed.host_str(), parsed.port_or_known_default()) else {
        return Err(OpenError::Unreachable);
    };
    let targets = match literal_ip(&parsed) {
        Some(ip) if addresses.allows(ip) => vec![SocketAddr::new(ip, port)],
        Some(_) => Err(not_allowed())?,
        None => match address::resolve(host, port, addresses).await {
            Ok(targets) => targets,
            Err(ResolveError::NotAllowed) => Err(not_allowed())?,
            Err(ResolveError::Failed(_)) => {
                log::line("socket not opened: name not resolved");
                return Err(OpenError::Unreachable);
            }
        },
    };
    let mut stream = None;
    for target in targets {
        if let Ok(s) = TcpStream::connect(target).await {
            stream = Some(s);
            break;
        }
    }
    let Some(stream) = stream else {
        log::line("socket not opened: can't connect");
        return Err(OpenError::Unreachable);
    };
    let config = WebSocketConfig::default()
        .max_message_size(Some(MAX_MESSAGE_BYTES))
        .max_frame_size(Some(MAX_MESSAGE_BYTES));
    match tokio_tungstenite::client_async_tls_with_config(url, stream, Some(config), None).await {
        Ok((socket, _)) => Ok(socket),
        Err(e) => {
            log::line(&format!("socket not opened: {}", ws_error_kind(&e)));
            Err(OpenError::Unreachable)
        }
    }
}

fn not_allowed() -> OpenError {
    log::line("socket not opened: address not allowed");
    OpenError::NotAllowed
}

/// The next message during the auth, within the request timeout.
async fn next_message(socket: &mut Socket) -> Result<Incoming, OpenError> {
    let read = async {
        loop {
            match socket.next().await {
                Some(Ok(Message::Text(text))) => return parse(text.as_str()),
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
