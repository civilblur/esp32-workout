//! The changes channel, `GET /api/v1/stream`: a WebSocket that only says "changes up to N exist" and the server's
//! time (spec 6d; `protocol/README.md`, "Changes channel"). The client then pulls as usual. A web stream also gets the
//! server's Home Assistant status and the watched media player's state (plan 6e, `ha::live`); a device's never does.

use super::AppState;
use crate::api::auth::AnyAuth;
use crate::api::error::ApiError;
use crate::slices::db::Credential;
use crate::slices::home_assistant::client::HaEvent;
use crate::slices::home_assistant::live;
use crate::slices::live_session::Published;
use crate::slices::streams::{OpenError, Owner, Place};
use axum::extract::ws::rejection::WebSocketUpgradeRejection;
use axum::extract::ws::{CloseFrame, Message, WebSocket, WebSocketUpgrade};
use axum::extract::{RawQuery, State};
use axum::http::{HeaderMap, StatusCode, header};
use axum::response::Response;
use std::sync::Arc;
use std::time::Duration;
use tokio::sync::broadcast::{self, error::RecvError};
use tokio::sync::watch;
use tokio::time::{Instant, interval_at, sleep_until, timeout, timeout_at};

/// The most a client may send in one message; the channel takes nothing from it.
const MAX_CLIENT_BYTES: usize = 1024;
const PING_EVERY: Duration = Duration::from_secs(30);
/// A client not heard from for this long (a pong counts) is gone.
const SILENT_AFTER: Duration = Duration::from_secs(75);
const MESSAGE_GAP: Duration = Duration::from_millis(200);
/// How long a closed stream waits for the client's side of the close.
const CLOSE_WAIT: Duration = Duration::from_secs(1);
const CLOSE_TOO_BIG: u16 = 1009;
const CLOSE_UNAUTHORIZED: u16 = 4401;

/// A browser sends the cookie on a WebSocket to any site's page, so `Origin` has to name this server (else another
/// site could open the stream as the owner).
fn same_origin(headers: &HeaderMap) -> bool {
    let text = |name| headers.get(name).and_then(|v| v.to_str().ok());
    let (Some(origin), Some(host)) = (text(header::ORIGIN), text(header::HOST)) else {
        return false;
    };
    origin.split_once("://").is_some_and(|(scheme, authority)| {
        matches!(scheme, "http" | "https") && authority.eq_ignore_ascii_case(host)
    })
}

/// Takes a place in the hub; the owner checks the credential again under the store lock.
fn open_place(state: &AppState, auth: &AnyAuth) -> Result<Place, ApiError> {
    let (owner, who): (Owner, &dyn Credential) = match auth {
        AnyAuth::Device(d) => (Owner::Device(d.device_id()), d),
        AnyAuth::Account(a) => (Owner::Session(a.session_hash().to_string()), a),
    };
    state.slices.streams.open(owner, who).map_err(|e| match e {
        OpenError::Unauthorized => ApiError::unauthorized(),
        OpenError::Busy => ApiError::new(
            StatusCode::SERVICE_UNAVAILABLE,
            "busy",
            "too many open streams, try again",
        ),
        OpenError::Store(e) => e.into(),
    })
}

/// `?live=1`: the stream also carries the live session state (GLOSSARY "Live session state").
fn asks_live(query: Option<&str>) -> bool {
    query.is_some_and(|q| q.split('&').any(|pair| pair == "live=1"))
}

pub async fn stream(
    auth: AnyAuth,
    State(state): State<AppState>,
    RawQuery(query): RawQuery,
    headers: HeaderMap,
    ws: Result<WebSocketUpgrade, WebSocketUpgradeRejection>,
) -> Result<Response, ApiError> {
    if matches!(auth, AnyAuth::Account(_)) && !same_origin(&headers) {
        return Err(ApiError::new(
            StatusCode::FORBIDDEN,
            "bad_origin",
            "Origin does not name this server",
        ));
    }
    let ws = ws.map_err(|r| ApiError::new(r.status(), "not_websocket", r.body_text()))?;
    let place = open_place(&state, &auth)?;
    // A device's token does not expire. Only a web stream hears Home Assistant.
    let (expires_at_ms, web) = match &auth {
        AnyAuth::Account(a) => (Some(a.expires_at_ms()), true),
        AnyAuth::Device(_) => (None, false),
    };
    let live = asks_live(query.as_deref()).then(|| state.slices.live_session.subscribe());
    Ok(ws
        .max_message_size(MAX_CLIENT_BYTES)
        .max_frame_size(MAX_CLIENT_BYTES)
        .on_upgrade(move |socket| serve(socket, state, place, expires_at_ms, web, live)))
}

/// False when the message could not be sent by `deadline`, so a client that stops reading cannot hold the task.
async fn send(socket: &mut WebSocket, message: Message, deadline: Instant) -> bool {
    matches!(timeout_at(deadline, socket.send(message)).await, Ok(Ok(())))
}

async fn close(mut socket: WebSocket, code: u16) {
    let frame = Message::Close(Some(CloseFrame {
        code,
        reason: "".into(),
    }));
    let _ = timeout(CLOSE_WAIT, async {
        if socket.send(frame).await.is_ok() {
            while let Some(Ok(_)) = socket.recv().await {}
        }
    })
    .await;
}

/// The next published live state of a `?live=1` stream; never for another (`None`).
async fn next_live(rx: &mut Option<watch::Receiver<Option<Arc<Published>>>>) -> bool {
    match rx {
        Some(rx) => rx.changed().await.is_ok(),
        None => std::future::pending().await,
    }
}

/// The next Home Assistant event of a web stream; never, for a device's (`None`).
async fn next_ha(events: &mut Option<broadcast::Receiver<HaEvent>>) -> Result<HaEvent, RecvError> {
    match events {
        Some(rx) => rx.recv().await,
        None => std::future::pending().await,
    }
}

/// One connection. Nothing queues for it: the store's watch holds only the newest `change_no`, read when a message is
/// due. A web session's stream ends with the session: its expiry is checked before anything is sent, so at the latest
/// at the next ping.
///
/// A web stream (`web`) opens with the Home Assistant status and the watched entities' states when known (R23), then
/// sends each Home Assistant event as it comes (not held by the 200 ms gap, which is for `changes`). Those events
/// queue in the connection task's 64-slot broadcast; a stream that falls further behind starts over from that moment
/// and gets the status and states again from the snapshot, instead of what it missed.
async fn serve(
    mut socket: WebSocket,
    state: AppState,
    mut place: Place,
    expires_at_ms: Option<i64>,
    web: bool,
    mut live: Option<watch::Receiver<Option<Arc<Published>>>>,
) {
    let expired = || expires_at_ms.is_some_and(|at| state.clock.now_ms() >= at);
    let mut changes = state.slices.records.subscribe_changes();
    // The first message says where the store is now.
    changes.mark_changed();
    let mut due = false;
    let mut next_send = Instant::now();
    // The live state: sent at open once there is one (never before the first load), then the latest, at least
    // `MESSAGE_GAP` apart.
    let mut live_due = live.as_ref().is_some_and(|rx| rx.borrow().is_some());
    let mut live_next_send = Instant::now();
    let mut heard = Instant::now();
    let mut ping = interval_at(Instant::now() + PING_EVERY, PING_EVERY);
    // Subscribed before the snapshot is read, so nothing between the two is missed (at worst a frame comes twice).
    let mut ha_events = web.then(|| state.ha_client.subscribe());
    let code = 'serve: {
        if web {
            if expired() {
                break 'serve CLOSE_UNAUTHORIZED;
            }
            for frame in live::snapshot_frames(state.ha_client.snapshot()) {
                if !send(&mut socket, Message::text(frame), heard + SILENT_AFTER).await {
                    return;
                }
            }
        }
        loop {
            tokio::select! {
                // In this order: an ended stream says nothing more, and a busy client cannot hold off the timers.
                biased;
                _ = &mut place.ended => break CLOSE_UNAUTHORIZED,
                _ = sleep_until(heard + SILENT_AFTER) => return,
                _ = ping.tick() => {
                    if expired() {
                        break CLOSE_UNAUTHORIZED;
                    }
                    if !send(&mut socket, Message::Ping(Default::default()), heard + SILENT_AFTER).await {
                        return;
                    }
                }
                _ = sleep_until(next_send), if due => {
                    if expired() {
                        break CLOSE_UNAUTHORIZED;
                    }
                    let change_no = *changes.borrow_and_update();
                    let text = format!(
                        r#"{{"type":"changes","change_no":{change_no},"server_time_ms":{}}}"#,
                        state.clock.now_ms()
                    );
                    if !send(&mut socket, Message::text(text), heard + SILENT_AFTER).await {
                        return;
                    }
                    due = false;
                    next_send = Instant::now() + MESSAGE_GAP;
                }
                changed = changes.changed(), if !due => match changed {
                    Ok(()) => due = true,
                    Err(_) => return,
                },
                _ = sleep_until(live_next_send), if live_due => {
                    if expired() {
                        break CLOSE_UNAUTHORIZED;
                    }
                    let held = live.as_mut().and_then(|rx| rx.borrow_and_update().clone());
                    if let Some(published) = held {
                        let text = published.message(state.clock.now_ms());
                        if !send(&mut socket, Message::text(text), heard + SILENT_AFTER).await {
                            return;
                        }
                        live_next_send = Instant::now() + MESSAGE_GAP;
                    }
                    live_due = false;
                }
                ok = next_live(&mut live), if live.is_some() && !live_due => {
                    if ok {
                        live_due = live.as_ref().is_some_and(|rx| rx.borrow().is_some());
                    } else {
                        live = None;
                    }
                }
                received = socket.recv() => match received {
                    Some(Ok(Message::Close(_))) | None => {
                        // Flushes the reply to the client's close.
                        let _ = timeout(CLOSE_WAIT, socket.recv()).await;
                        return;
                    }
                    Some(Ok(_)) => heard = Instant::now(),
                    // Over the size limit; on a broken connection the close is not delivered anyway.
                    Some(Err(_)) => break CLOSE_TOO_BIG,
                },
                // Last: a burst of Home Assistant events never holds off the client's pongs.
                received = next_ha(&mut ha_events), if ha_events.is_some() => {
                    if expired() {
                        break CLOSE_UNAUTHORIZED;
                    }
                    let frames = ha_events
                        .as_mut()
                        .and_then(|rx| live::catch_up(rx, received, || state.ha_client.snapshot()));
                    let Some(frames) = frames else {
                        ha_events = None;
                        continue;
                    };
                    for frame in frames {
                        if !send(&mut socket, Message::text(frame), heard + SILENT_AFTER).await {
                            return;
                        }
                    }
                }
            }
        }
    };
    // The place is free while the close is still on its way.
    drop(place);
    close(socket, code).await;
}
