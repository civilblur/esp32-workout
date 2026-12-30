//! The changes channel, `GET /api/v1/stream` (spec 6d), over a real listener.

mod common;
use common::*;
use futures_util::{SinkExt, StreamExt};
use serde_json::{Value, json};
use std::net::SocketAddr;
use std::time::Duration;
use tokio::net::TcpStream;
use tokio::time::timeout;
use tokio_tungstenite::tungstenite::client::IntoClientRequest;
use tokio_tungstenite::tungstenite::{Error, Message};
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream};
use workoutd::api::router;
use workoutd::slices::accounts::SESSION_MS;

type Ws = WebSocketStream<MaybeTlsStream<TcpStream>>;

const WAIT: Duration = Duration::from_secs(5);

async fn serve(app: &TestApp) -> SocketAddr {
    let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    let router = router(app.state.clone());
    tokio::spawn(async move { axum::serve(listener, router).await.unwrap() });
    addr
}

/// The open stream, or the status and body the upgrade was refused with.
async fn connect(addr: SocketAddr, headers: &[(&'static str, String)]) -> Result<Ws, (u16, Value)> {
    let mut req = format!("ws://{addr}/api/v1/stream")
        .into_client_request()
        .unwrap();
    for (name, value) in headers {
        req.headers_mut().insert(*name, value.parse().unwrap());
    }
    match tokio_tungstenite::connect_async(req).await {
        Ok((ws, _)) => Ok(ws),
        Err(Error::Http(r)) => {
            let body = r.body().as_deref().unwrap_or_default();
            let json = serde_json::from_slice(body).unwrap_or(Value::Null);
            Err((r.status().as_u16(), json))
        }
        Err(e) => panic!("connect: {e}"),
    }
}

async fn device(addr: SocketAddr, token: &str) -> Result<Ws, (u16, Value)> {
    connect(addr, &[("authorization", format!("Bearer {token}"))]).await
}

/// A web stream opens with the Home Assistant status (plan 6e); these servers have no Home Assistant login.
async fn web(addr: SocketAddr, cookie: &str) -> Result<Ws, (u16, Value)> {
    let headers = [
        ("cookie", cookie.to_string()),
        ("origin", format!("http://{addr}")),
    ];
    let mut ws = connect(addr, &headers).await?;
    assert_eq!(
        message(&mut ws).await,
        json!({"type": "ha_status", "status": "logged_out"})
    );
    Ok(ws)
}

/// The next frame that is not a ping or pong; `None` when the connection is over.
async fn frame(ws: &mut Ws) -> Option<Message> {
    loop {
        match timeout(WAIT, ws.next()).await.expect("a frame in time") {
            Some(Ok(Message::Ping(_) | Message::Pong(_))) => {}
            Some(Ok(m)) => return Some(m),
            _ => return None,
        }
    }
}

async fn message(ws: &mut Ws) -> Value {
    match frame(ws).await {
        Some(Message::Text(t)) => {
            assert!(t.len() <= 256, "{t}");
            serde_json::from_str(&t).unwrap()
        }
        other => panic!("expected a message, got {other:?}"),
    }
}

async fn close_code(ws: &mut Ws) -> u16 {
    match frame(ws).await {
        Some(Message::Close(Some(c))) => c.code.into(),
        other => panic!("expected a close, got {other:?}"),
    }
}

async fn assert_quiet(ws: &mut Ws) {
    let got = timeout(Duration::from_millis(500), ws.next()).await;
    assert!(got.is_err(), "expected nothing, got {got:?}");
}

fn changes(change_no: i64) -> Value {
    json!({"type": "changes", "change_no": change_no, "server_time_ms": T0})
}

fn max_no(app: &TestApp) -> i64 {
    app.state.slices.records.max_change_no().unwrap()
}

/// One new record straight into the store, as any write path would leave it.
fn commit(app: &TestApp, n: u32) {
    let record = rec(
        "session",
        &hex_id(n),
        T0 + i64::from(n),
        W_DEV,
        i64::from(n),
        json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": "2026-12-24"}),
    );
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[record]).unwrap();
}

async fn login(app: &TestApp) -> String {
    let body = json!({"username": "owner", "password": "secret1"});
    let r = app
        .call("POST", "/api/v1/login", Some(body), &Auth::None)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    cookie_pair(&r.headers)
}

#[tokio::test]
async fn device_stream_says_changes() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    let at_open = max_no(&app);
    assert!(at_open > 0);
    assert_eq!(message(&mut ws).await, changes(at_open));

    let session =
        json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": "2026-12-24"});
    let push = batch(
        W_DEV,
        vec![rec("session", &hex_id(1), T0, W_DEV, 1, session)],
    );
    let push = serde_json::to_value(push).unwrap();
    let r = app
        .call("POST", "/api/v1/sync", Some(push), &Auth::Bearer(token))
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert!(max_no(&app) > at_open);
    let got = timeout(Duration::from_secs(1), message(&mut ws)).await;
    assert_eq!(got.expect("within 1 s"), changes(max_no(&app)));
}

#[tokio::test]
async fn web_stream_with_cookie() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let mut ws = web(serve(&app).await, &cookie).await.unwrap();
    let at_open = max_no(&app);
    assert_eq!(message(&mut ws).await, changes(at_open));

    // A web write is one of the commits that are told.
    let write = json!({"records": [{"id": hex_id(900), "kind": "exercise", "hidden": false,
        "data": {"name": "Dips", "muscle_group": "chest", "equipment": "bodyweight", "rest_s": 90},
        "base_change_no": 0}]});
    let r = app
        .call(
            "POST",
            "/api/v1/records",
            Some(write),
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(message(&mut ws).await, changes(at_open + 1));
}

#[tokio::test]
async fn seed_is_told_and_a_commit_that_moves_nothing_is_not() {
    let app = TestApp::unseeded();
    let cookie = app.account_cookie().await;
    let mut ws = web(serve(&app).await, &cookie).await.unwrap();
    assert_eq!(message(&mut ws).await, changes(0));
    app.state.slices.records.apply_seed().unwrap();
    assert_eq!(message(&mut ws).await, changes(max_no(&app)));
    app.state.slices.records.apply_seed().unwrap();
    assert_quiet(&mut ws).await;
}

#[tokio::test]
async fn foreign_origin_is_refused() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let addr = serve(&app).await;
    let other_port = format!("http://127.0.0.1:{}", addr.port().wrapping_add(1));
    for origin in [
        Some("http://evil.example".to_string()),
        Some(other_port),
        Some("null".to_string()),
        None,
    ] {
        let mut headers = vec![("cookie", cookie.clone())];
        headers.extend(origin.clone().map(|o| ("origin", o)));
        let (status, body) = connect(addr, &headers).await.expect_err("refused");
        assert_eq!(
            (status, &body["error"]),
            (403, &json!("bad_origin")),
            "{origin:?}"
        );
    }
}

#[tokio::test]
async fn bad_token_is_401() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let addr = serve(&app).await;
    for headers in [
        vec![("authorization", format!("Bearer {}", "0".repeat(64)))],
        // A bearer header is judged as a device only, never by the cookie beside it.
        vec![
            ("authorization", "Bearer nonsense".to_string()),
            ("cookie", cookie),
            ("origin", format!("http://{addr}")),
        ],
        vec![("cookie", format!("sibyl_session={}", "0".repeat(64)))],
        vec![],
    ] {
        let (status, body) = connect(addr, &headers).await.expect_err("refused");
        assert_eq!((status, &body["error"]), (401, &json!("unauthorized")));
    }
}

#[tokio::test]
async fn a_plain_get_is_refused_in_the_error_shape() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let r = app
        .call("GET", "/api/v1/stream", None, &Auth::Bearer(token))
        .await;
    assert!(matches!(r.status, 400 | 426), "{}", r.status);
    assert_eq!(r.json["error"], "not_websocket", "{}", r.text);
}

#[tokio::test]
async fn revoke_closes_4401() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let first = app.pair_with_cookie(&cookie, "first").await;
    let second = app.pair_with_cookie(&cookie, "second").await;
    let addr = serve(&app).await;
    let mut a = device(addr, &first).await.unwrap();
    let mut b = device(addr, &second).await.unwrap();
    message(&mut a).await;
    message(&mut b).await;
    let id = app
        .call("GET", "/api/v1/device", None, &Auth::Bearer(first.clone()))
        .await
        .json["device_id"]
        .clone();
    let r = app
        .call(
            "DELETE",
            &format!("/api/v1/devices/{id}"),
            None,
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(close_code(&mut a).await, 4401);
    commit(&app, 1);
    assert_eq!(message(&mut b).await, changes(max_no(&app)));
    assert_eq!(device(addr, &first).await.expect_err("revoked").0, 401);
}

#[tokio::test]
async fn logout_closes_the_web_stream_4401() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let other = login(&app).await;
    let addr = serve(&app).await;
    let mut a = web(addr, &cookie).await.unwrap();
    let mut b = web(addr, &other).await.unwrap();
    message(&mut a).await;
    message(&mut b).await;
    let r = app
        .call("POST", "/api/v1/logout", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 204);
    assert_eq!(close_code(&mut a).await, 4401);
    assert_quiet(&mut b).await;
}

#[tokio::test]
async fn password_change_closes_the_other_sessions_4401() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let other = login(&app).await;
    let addr = serve(&app).await;
    let mut mine = web(addr, &cookie).await.unwrap();
    let mut theirs = web(addr, &other).await.unwrap();
    message(&mut mine).await;
    message(&mut theirs).await;
    let body = json!({"current_password": "secret1", "new_password": "secret2"});
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            Some(body),
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(close_code(&mut theirs).await, 4401);
    assert_quiet(&mut mine).await;
}

#[tokio::test]
async fn removing_an_account_closes_its_streams_4401() {
    let app = TestApp::new();
    let owner = app.account_cookie().await;
    let guest = json!({"username": "guest", "password": "secret1"});
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            Some(guest.clone()),
            &Auth::Cookie(owner.clone()),
        )
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    let r = app
        .call("POST", "/api/v1/login", Some(guest), &Auth::None)
        .await;
    let guest = cookie_pair(&r.headers);
    let addr = serve(&app).await;
    let mut a = web(addr, &owner).await.unwrap();
    let mut b = web(addr, &guest).await.unwrap();
    message(&mut a).await;
    message(&mut b).await;
    let r = app
        .call(
            "DELETE",
            "/api/v1/accounts/guest",
            None,
            &Auth::Cookie(owner),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(close_code(&mut b).await, 4401);
    assert_quiet(&mut a).await;
}

#[tokio::test]
async fn a_login_over_an_old_cookie_closes_the_old_session() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let mut ws = web(serve(&app).await, &cookie).await.unwrap();
    message(&mut ws).await;
    let body = json!({"username": "owner", "password": "secret1"});
    let r = app
        .call("POST", "/api/v1/login", Some(body), &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(close_code(&mut ws).await, 4401);
}

/// The server's task does not run between these commits (one thread, no await), so a queue would hold all 1000.
#[tokio::test]
async fn stalled_client_gets_only_the_latest() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    message(&mut ws).await;
    for n in 1..=1000 {
        commit(&app, n);
    }
    assert_eq!(message(&mut ws).await, changes(max_no(&app)));
    assert_quiet(&mut ws).await;
}

#[tokio::test]
async fn at_most_one_message_per_200_ms() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    message(&mut ws).await;
    let opened = std::time::Instant::now();
    commit(&app, 1);
    message(&mut ws).await;
    commit(&app, 2);
    assert_eq!(message(&mut ws).await, changes(max_no(&app)));
    // Three messages: two gaps of 200 ms, less what passed before the first one reached us.
    assert!(
        opened.elapsed() >= Duration::from_millis(350),
        "{:?}",
        opened.elapsed()
    );
}

#[tokio::test]
async fn silent_client_closed_after_75_s() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    message(&mut ws).await;
    tokio::time::pause();
    // Nobody reads `ws`, so no ping is answered.
    tokio::time::sleep(Duration::from_secs(70)).await;
    assert_eq!(app.state.slices.streams.open_streams(), 1);
    tokio::time::sleep(Duration::from_secs(10)).await;
    assert_eq!(app.state.slices.streams.open_streams(), 0);
    tokio::time::resume();
    assert_eq!(frame(&mut ws).await, None);
}

#[tokio::test]
async fn a_client_that_answers_pings_stays_open() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    message(&mut ws).await;
    tokio::time::pause();
    for _ in 0..4 {
        let got = ws.next().await;
        assert!(matches!(got, Some(Ok(Message::Ping(_)))), "{got:?}");
        // Sends the pong tungstenite queued.
        ws.flush().await.unwrap();
    }
    assert_eq!(app.state.slices.streams.open_streams(), 1);
}

#[tokio::test]
async fn the_65th_stream_is_busy() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let addr = serve(&app).await;
    let mut open = Vec::new();
    for _ in 0..64 {
        open.push(device(addr, &token).await.unwrap());
    }
    let (status, body) = device(addr, &token).await.expect_err("refused");
    assert_eq!((status, &body["error"]), (503, &json!("busy")));
    // A closed stream frees its place.
    open.pop().unwrap().close(None).await.unwrap();
    timeout(WAIT, async {
        while device(addr, &token).await.is_err() {
            tokio::time::sleep(Duration::from_millis(20)).await;
        }
    })
    .await
    .expect("a free place");
}

#[tokio::test]
async fn text_over_1_kib_closes_1009() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let addr = serve(&app).await;
    let mut ws = device(addr, &token).await.unwrap();
    message(&mut ws).await;
    ws.send(Message::text("x".repeat(1024))).await.unwrap();
    assert_quiet(&mut ws).await;
    ws.send(Message::text("x".repeat(1025))).await.unwrap();
    assert_eq!(close_code(&mut ws).await, 1009);
}

/// Past the end of a session made at T0.
const EXPIRED: i64 = T0 + SESSION_MS;

#[tokio::test]
async fn an_expired_session_closes_the_stream_4401_before_it_says_more() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let addr = serve(&app).await;
    let mut session = web(addr, &cookie).await.unwrap();
    let mut device = device(addr, &token).await.unwrap();
    message(&mut session).await;
    message(&mut device).await;

    app.clock.set(EXPIRED - 1);
    commit(&app, 1);
    assert_eq!(message(&mut session).await["change_no"], max_no(&app));
    message(&mut device).await;

    app.clock.set(EXPIRED);
    commit(&app, 2);
    assert_eq!(close_code(&mut session).await, 4401);
    // A device's token has no end of its own.
    assert_eq!(message(&mut device).await["change_no"], max_no(&app));
}

#[tokio::test]
async fn an_idle_stream_of_an_expired_session_closes_at_the_next_ping() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let mut ws = web(serve(&app).await, &cookie).await.unwrap();
    message(&mut ws).await;
    app.clock.set(EXPIRED);
    tokio::time::pause();
    tokio::time::sleep(Duration::from_secs(31)).await;
    tokio::time::resume();
    assert_eq!(close_code(&mut ws).await, 4401);
}

#[tokio::test]
async fn purging_an_expired_session_closes_its_stream() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let mut ws = web(serve(&app).await, &cookie).await.unwrap();
    message(&mut ws).await;
    app.clock.set(EXPIRED);
    // Any login purges; this one brings no cookie, commits no change, and no ping is due.
    login(&app).await;
    assert_eq!(close_code(&mut ws).await, 4401);
}

// The live session state (`?live=1`, spec "The stream: the `live` message").

async fn connect_live(addr: SocketAddr, headers: &[(&'static str, String)]) -> Ws {
    let mut req = format!("ws://{addr}/api/v1/stream?live=1")
        .into_client_request()
        .unwrap();
    for (name, value) in headers {
        req.headers_mut().insert(*name, value.parse().unwrap());
    }
    tokio_tungstenite::connect_async(req).await.expect("open").0
}

/// The next `live` message, skipping the others.
async fn next_live(ws: &mut Ws) -> Value {
    loop {
        match frame(ws).await {
            Some(Message::Text(t)) => {
                assert!(t.len() <= 1024, "{t}");
                let v: Value = serde_json::from_str(&t).unwrap();
                if v["type"] == "live" {
                    return v;
                }
            }
            other => panic!("expected a message, got {other:?}"),
        }
    }
}

fn set_record(n: u32, at: i64) -> workoutd::protocol::Record {
    rec(
        "set",
        &hex_id(1000 + n),
        at,
        W_DEV,
        i64::from(1000 + n),
        json!({"session_id": hex_id(900), "exercise_id": hex_id(901), "set_no": 1, "weight_g": 1000,
               "reps": 5, "logged_at_ms": at}),
    )
}

/// A session and an exercise the sets can count in.
fn live_world(app: &TestApp) {
    let session = rec(
        "session",
        &hex_id(900),
        T0,
        W_DEV,
        900,
        json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": "2026-12-24"}),
    );
    let exercise = rec(
        "exercise",
        &hex_id(901),
        T0,
        W_DEV,
        901,
        json!({"name": "Bench", "primary": "chest", "secondary": [], "equipment": "barbell",
               "sets": 3, "reps": 10, "rest_s": 90}),
    );
    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[session, exercise],
    )
    .unwrap();
}

#[tokio::test]
async fn stream_with_live_gets_the_state_at_open_and_on_a_set() {
    let app = TestApp::new();
    live_world(&app);
    let token = app.device_token("dev").await;
    let addr = serve(&app).await;
    let mut dev = connect_live(addr, &[("authorization", format!("Bearer {token}"))]).await;
    let at_open = next_live(&mut dev).await;
    assert_eq!(at_open["session"], Value::Null);
    assert_eq!(at_open["change_no"], max_no(&app));
    assert_eq!(at_open["server_time_ms"], T0);
    assert!(at_open["db_id"].is_string());
    let cookie = login(&app).await;
    let mut webs = connect_live(
        addr,
        &[("cookie", cookie), ("origin", format!("http://{addr}"))],
    )
    .await;
    next_live(&mut webs).await;

    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[set_record(1, T0)],
    )
    .unwrap();
    for ws in [&mut dev, &mut webs] {
        let got = timeout(Duration::from_secs(1), next_live(ws))
            .await
            .expect("within 1 s");
        assert_eq!(got["session"]["last_set"]["id"], hex_id(1001));
        assert_eq!(got["session"]["rest"]["ends_at_ms"], T0 + 90_000);
        assert_eq!(got["change_no"], max_no(&app));
    }
}

#[tokio::test]
async fn stream_with_live_gets_every_change_number() {
    let app = TestApp::new();
    live_world(&app);
    let token = app.device_token("dev").await;
    let mut ws = connect_live(
        serve(&app).await,
        &[("authorization", format!("Bearer {token}"))],
    )
    .await;
    next_live(&mut ws).await;
    // A session that moves no live field (no set of its own): the stamp still comes.
    commit(&app, 1);
    let got = next_live(&mut ws).await;
    assert_eq!(got["change_no"], max_no(&app));
}

#[tokio::test]
async fn stream_without_live_gets_no_live_message() {
    let app = TestApp::new();
    live_world(&app);
    let token = app.device_token("dev").await;
    let mut ws = device(serve(&app).await, &token).await.unwrap();
    message(&mut ws).await;
    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[set_record(1, T0)],
    )
    .unwrap();
    assert_eq!(message(&mut ws).await["type"], "changes");
    assert_quiet(&mut ws).await;
}

#[tokio::test]
async fn live_messages_are_at_least_200_ms_apart_and_the_latest() {
    let app = TestApp::new();
    live_world(&app);
    let token = app.device_token("dev").await;
    let mut ws = connect_live(
        serve(&app).await,
        &[("authorization", format!("Bearer {token}"))],
    )
    .await;
    next_live(&mut ws).await;
    // A quiet spell longer than the gap after the message at open.
    tokio::time::sleep(Duration::from_millis(250)).await;
    let first = std::time::Instant::now();
    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[set_record(1, T0)],
    )
    .unwrap();
    next_live(&mut ws).await;
    let quiet_spell = first.elapsed();
    let second = std::time::Instant::now();
    for n in 2..=20 {
        workoutd::slices::records::seams::apply_versions(
            &app.state.slices.records,
            &[set_record(n, T0 + i64::from(n))],
        )
        .unwrap();
    }
    let got = next_live(&mut ws).await;
    assert!(
        second.elapsed() >= Duration::from_millis(150),
        "{:?}",
        second.elapsed()
    );
    assert_eq!(got["session"]["last_set"]["id"], hex_id(1020));
    assert_eq!(got["change_no"], max_no(&app));
    // The first after a quiet spell went at once.
    assert!(quiet_spell < Duration::from_millis(150), "{quiet_spell:?}");
}
