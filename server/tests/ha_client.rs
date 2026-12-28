//! The Home Assistant connection task (plan 6e, Task 6e-3) against a fake Home Assistant on 127.0.0.1.
//!
//! Time: every test runs on tokio's paused clock with `Frozen` held, so the clock moves only by
//! `tokio::time::advance` (no auto-advance while the runtime waits on the fake's sockets). The tests wait for what
//! the fake saw (`wait_until`) or for the task's events, never on a fixed sleep; `real_wait` only backs "nothing
//! happened" checks, which can't fail for a correct task.

mod common;

use common::fake_ha::{self, FakeHa, RefreshAnswer, Script, real_wait};
use common::*;
use serde_json::{Value, json};
use std::collections::{HashMap, VecDeque};
use std::path::PathBuf;
use std::time::Duration;
use tokio::sync::broadcast;
use tokio::time::advance;
use workoutd::ha::client::{HaCallError, HaEvent, HaStatus, ServiceCall};
use workoutd::ha::secret::Secret;
use workoutd::ha::session_file::{self, HaSessionFile};
use workoutd::ha::{HaEnvLogin, HaState};
use workoutd::ids::seed_id;

const MP: &str = "media_player.kitchen";
const MP2: &str = "media_player.office";
/// Expires in 30 min: no refresh before the connect.
const FRESH: i64 = T0 + 1_800_000;
/// Expires within the 60 s margin: refreshed before the connect.
const STALE: i64 = T0 + 30_000;

struct Conn {
    app: TestApp,
    dir: PathBuf,
    fake: FakeHa,
    events: broadcast::Receiver<HaEvent>,
    _frozen: Frozen,
}

struct Setup {
    script: Script,
    /// A session file at the fake, expiring then.
    file: Option<i64>,
    /// The `ha_settings` record's media player.
    player: Option<&'static str>,
    env: bool,
}

impl Default for Setup {
    fn default() -> Self {
        Setup {
            script: playing(),
            file: Some(FRESH),
            player: Some(MP),
            env: false,
        }
    }
}

/// A fake whose two media players play.
fn playing() -> Script {
    let state = |title: &str| {
        json!({"s": "playing", "a": {"media_title": title, "media_artist": "Band",
            "media_duration": 200, "media_position": 10,
            "media_position_updated_at": "2026-12-24T10:00:00+00:00", "volume_level": 0.4,
            "friendly_name": "Kitchen", "entity_picture": "/api/media_player_proxy/x?token=abc"},
            "c": "ctx", "lc": 1.0})
    };
    Script {
        entities: HashMap::from([
            (MP.to_string(), state("Song A")),
            (MP2.to_string(), state("Song B")),
        ]),
        ..Script::default()
    }
}

fn session_at(url: &str, expires_at_ms: i64) -> HaSessionFile {
    HaSessionFile {
        url: url.to_string(),
        username: fake_ha::USERNAME.into(),
        access_token: Secret::from(fake_ha::ACCESS_TOKEN),
        refresh_token: Secret::from(fake_ha::REFRESH_TOKEN),
        expires_at_ms,
    }
}

async fn start(s: Setup) -> Conn {
    let frozen = Frozen::new();
    let fake = FakeHa::start(s.script).await;
    let dir = temp_dir();
    if let Some(expires) = s.file {
        session_file::write(&dir, &session_at(&fake.url, expires)).unwrap();
    }
    let env = s.env.then(|| HaEnvLogin {
        url: fake.url.clone(),
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    });
    let mut app = TestApp::new();
    app.state = app
        .state
        .clone()
        .with_ha(HaState::new(Some(dir.clone()), env));
    if let Some(p) = s.player {
        set_player(&app, Some(p), false, 1);
    }
    let events = app.state.ha_client.subscribe();
    app.state.start_ha();
    Conn {
        app,
        dir,
        fake,
        events,
        _frozen: frozen,
    }
}

/// Writes the `ha_settings` record (version `n`, newer wins) through the store.
fn set_player(app: &TestApp, player: Option<&str>, hidden: bool, n: i64) {
    let data = match player {
        Some(p) => json!({"media_player": {"entity_id": p, "name": "Speaker"}}),
        None => json!({"media_player": null}),
    };
    let mut r = rec(
        "ha_settings",
        &seed_id("ha_settings", "main"),
        T0 + n,
        W_A,
        n,
        data,
    );
    r.seq = None;
    r.hidden = hidden;
    workoutd::store::records::apply_records(&mut app.state.store.lock(), &[r], T0).unwrap();
}

impl Conn {
    async fn next_event(&mut self) -> HaEvent {
        within("an event", self.events.recv()).await.unwrap()
    }

    /// Waits for `Status(status)`, passing over everything before it.
    async fn wait_status(&mut self, status: HaStatus) {
        loop {
            if self.next_event().await == HaEvent::Status(status) {
                return;
            }
        }
    }

    /// The next `State` event, passing over status events.
    async fn next_state(&mut self) -> (String, String, Value) {
        loop {
            if let HaEvent::State {
                entity_id,
                state,
                attributes,
            } = self.next_event().await
            {
                return (entity_id, state, attributes);
            }
        }
    }

    async fn connected_and_subscribed(&mut self, n: usize) {
        self.wait_status(HaStatus::Connected).await;
        self.fake
            .wait_until("the subscription", |f| f.ws().subscriptions.len() >= n)
            .await;
    }

    fn file(&self) -> Option<HaSessionFile> {
        session_file::read(&self.dir).unwrap()
    }

    fn status(&self) -> HaStatus {
        self.app.state.ha_client.status()
    }

    fn connects(&self) -> usize {
        self.fake.ws().connects.len()
    }
}

/// 200 real milliseconds pass with the tokio clock where it is: for "nothing happens" checks.
async fn settle() {
    real_wait(Duration::from_millis(200)).await;
}

#[tokio::test(start_paused = true)]
async fn auth_then_subscribe_with_exactly_the_media_player() {
    let mut c = start(Setup::default()).await;
    assert_eq!(c.next_event().await, HaEvent::Status(HaStatus::Connecting));
    assert_eq!(c.next_event().await, HaEvent::Status(HaStatus::Connected));
    c.fake
        .wait_until("the subscription", |f| f.ws().subscriptions.len() == 1)
        .await;
    let ws = c.fake.ws();
    assert_eq!(ws.subscriptions, vec![vec![MP.to_string()]]);
    assert_eq!(ws.auths, vec![fake_ha::ACCESS_TOKEN.to_string()]);
    // The token travels in the auth message only, never in the URL.
    assert_eq!(ws.uris, vec!["/api/websocket".to_string()]);
    assert_eq!(c.status(), HaStatus::Connected);

    let cookie = c.app.account_cookie().await;
    let r = c
        .app
        .call("GET", "/api/v1/ha", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.json["status"], "connected", "{}", r.text);
}

#[tokio::test(start_paused = true)]
async fn a_state_change_sends_one_trimmed_state_and_the_same_state_again_none() {
    let mut c = start(Setup::default()).await;
    let (id, state, attributes) = c.next_state().await;
    assert_eq!((id.as_str(), state.as_str()), (MP, "playing"));
    let mut expected = json!({"media_title": "Song A", "media_artist": "Band", "media_duration": 200,
        "media_position": 10, "media_position_updated_at": "2026-12-24T10:00:00+00:00", "volume_level": 0.4});
    assert_eq!(attributes, expected);

    c.fake
        .push_change(MP, json!({"+": {"s": "paused", "lc": 2.0}}));
    let (_, state, attributes) = c.next_state().await;
    assert_eq!(state, "paused");
    assert_eq!(attributes, expected);

    // The same state again, then an attribute that isn't kept: nothing. The next real change is the next event.
    c.fake
        .push_change(MP, json!({"+": {"s": "paused", "lu": 3.0}}));
    c.fake
        .push_change(MP, json!({"+": {"a": {"friendly_name": "Kitchen 2"}}}));
    c.fake
        .push_change(MP, json!({"+": {"a": {"volume_level": 0.5}}}));
    let (_, state, attributes) = c.next_state().await;
    expected["volume_level"] = json!(0.5);
    assert_eq!(state, "paused");
    assert_eq!(attributes, expected);
}

#[tokio::test(start_paused = true)]
async fn without_the_record_nothing_is_watched_until_it_is_written() {
    let mut c = start(Setup {
        player: None,
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Connected).await;
    set_player(&c.app, Some(MP), false, 1);
    c.fake
        .wait_until("the subscription", |f| f.ws().subscriptions.len() == 1)
        .await;
    // Nothing was subscribed before the record: the first subscription is the player's.
    assert_eq!(c.fake.ws().subscriptions, vec![vec![MP.to_string()]]);
    assert!(c.fake.ws().unsubscribes.is_empty());
}

#[tokio::test(start_paused = true)]
async fn the_media_player_changes_unsubscribe_then_subscribe_the_new_one() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    let (id, _, _) = c.next_state().await;
    assert_eq!(id, MP);

    set_player(&c.app, Some(MP2), false, 2);
    c.fake
        .wait_until("the new subscription", |f| f.ws().subscriptions.len() == 2)
        .await;
    let ws = c.fake.ws();
    assert_eq!(ws.subscriptions[1], vec![MP2.to_string()]);
    // The old one went first, on the same socket.
    assert_eq!(ws.unsubscribes.len(), 1);
    let (id, _, attributes) = c.next_state().await;
    assert_eq!(id, MP2);
    assert_eq!(attributes["media_title"], "Song B");

    // Another record change that keeps the player: nothing new.
    set_player(&c.app, Some(MP2), false, 3);
    // Hidden: unsubscribed, nothing watched.
    set_player(&c.app, Some(MP2), true, 4);
    c.fake
        .wait_until("the unsubscribe", |f| f.ws().unsubscribes.len() == 2)
        .await;
    // A null player: still nothing.
    set_player(&c.app, None, false, 5);
    set_player(&c.app, Some(MP), false, 6);
    c.fake
        .wait_until("the third subscription", |f| {
            f.ws().subscriptions.len() == 3
        })
        .await;
    let ws = c.fake.ws();
    assert_eq!(ws.subscriptions[2], vec![MP.to_string()]);
    assert_eq!(ws.unsubscribes.len(), 2);
    assert_eq!(c.connects(), 1);
}

#[tokio::test(start_paused = true)]
async fn refresh_at_expiry_minus_60_s() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    advance(Duration::from_secs(1739)).await;
    settle().await;
    assert_eq!(c.fake.refresh_calls(), 0);
    advance(Duration::from_secs(1)).await;
    c.fake
        .wait_until("the refresh", |f| f.refresh_calls() == 1)
        .await;
    // A round trip through the task: the refresh is done and written by then.
    c.app.state.ha_client.fetch_states().await.unwrap();
    let file = c.file().unwrap();
    assert_eq!(
        file.access_token.expose(),
        c.fake.refreshed_access_tokens()[0]
    );
    assert_eq!(file.refresh_token.expose(), fake_ha::REFRESH_TOKEN);
    assert_eq!(file.expires_at_ms, T0 + fake_ha::EXPIRES_IN_S * 1000);
    // The socket stays up.
    assert_eq!(c.connects(), 1);
    assert_eq!(c.status(), HaStatus::Connected);
}

#[tokio::test(start_paused = true)]
async fn a_401_on_rest_refreshes_once_then_retries() {
    let mut script = playing();
    script.states = json!([{"entity_id": MP, "state": "playing",
        "attributes": {"friendly_name": "Kitchen"}, "last_changed": "x"}]);
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    c.fake.expire_access_tokens();
    let states = c.app.state.ha_client.fetch_states().await.unwrap();
    assert_eq!(states.len(), 1);
    assert_eq!(states[0].entity_id, MP);
    assert_eq!(states[0].state, "playing");
    assert_eq!(states[0].attributes["friendly_name"], "Kitchen");
    assert_eq!(c.fake.refresh_calls(), 1);
    assert_eq!(c.fake.calls_to("/api/states").len(), 2);
    assert_eq!(
        c.file().unwrap().access_token.expose(),
        c.fake.refreshed_access_tokens()[0]
    );

    // The same through `call`: one refresh, then the retry.
    c.fake.expire_access_tokens();
    let r = c
        .app
        .state
        .ha_client
        .call(ServiceCall {
            domain: "media_player".into(),
            service: "media_play_pause".into(),
            entity_id: MP.into(),
            data: json!({}),
        })
        .await;
    assert_eq!(r, Ok(()));
    assert_eq!(c.fake.refresh_calls(), 2);
    assert_eq!(
        c.fake
            .calls_to("/api/services/media_player/media_play_pause")
            .len(),
        2
    );
}

#[tokio::test(start_paused = true)]
async fn proxy_403_keeps_the_session() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::Html403]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Unreachable).await;
    let file = c.file().expect("the session is kept");
    assert_eq!(file.access_token.expose(), fake_ha::ACCESS_TOKEN);
    assert_eq!(file.refresh_token.expose(), fake_ha::REFRESH_TOKEN);
    assert_eq!(c.fake.refresh_calls(), 1);
    assert_eq!(c.connects(), 0);

    // Tried again after the backoff's first step.
    advance(Duration::from_millis(999)).await;
    settle().await;
    assert_eq!(c.fake.refresh_calls(), 1);
    advance(Duration::from_millis(1)).await;
    c.wait_status(HaStatus::Connected).await;
    assert_eq!(c.fake.refresh_calls(), 2);
    assert_eq!(
        c.file().unwrap().access_token.expose(),
        c.fake.refreshed_access_tokens()[0]
    );
}

#[tokio::test(start_paused = true)]
async fn invalid_grant_erases_the_file_and_logs_out() {
    for answer in [RefreshAnswer::InvalidGrant, RefreshAnswer::AccessDenied] {
        let mut script = playing();
        script.refresh_answers = VecDeque::from([answer]);
        let mut c = start(Setup {
            script,
            file: Some(STALE),
            ..Setup::default()
        })
        .await;
        c.wait_status(HaStatus::LoggedOut).await;
        assert!(c.file().is_none(), "{answer:?}");
        assert_eq!(c.status(), HaStatus::LoggedOut);
        assert_eq!(
            c.app.state.ha_client.fetch_states().await,
            Err(HaCallError::LoggedOut)
        );
        // Not tried again.
        advance(Duration::from_secs(60)).await;
        settle().await;
        assert_eq!(c.fake.refresh_calls(), 1);
        assert_eq!(c.connects(), 0);
    }
}

#[tokio::test(start_paused = true)]
async fn auth_invalid_twice_backs_off_1_s_then_2_s() {
    let mut script = playing();
    script.auth_invalid = 2;
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    // The first auth_invalid: one refresh, then the backoff.
    c.wait_status(HaStatus::Unreachable).await;
    assert_eq!(c.fake.refresh_calls(), 1);
    assert_eq!(c.connects(), 1);
    advance(Duration::from_millis(999)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    advance(Duration::from_millis(1)).await;
    c.fake
        .wait_until("connect 2", |f| f.ws().connects.len() == 2)
        .await;
    // The second: no refresh, the backoff's next step.
    c.wait_status(HaStatus::Unreachable).await;
    assert_eq!(c.fake.refresh_calls(), 1);
    advance(Duration::from_millis(1999)).await;
    settle().await;
    assert_eq!(c.connects(), 2);
    advance(Duration::from_millis(1)).await;
    c.wait_status(HaStatus::Connected).await;
    let ws = c.fake.ws();
    assert_eq!(ws.connects[1] - ws.connects[0], Duration::from_secs(1));
    assert_eq!(ws.connects[2] - ws.connects[1], Duration::from_secs(2));
    assert_eq!(
        ws.auths[2],
        c.fake.refreshed_access_tokens()[0],
        "the refreshed token"
    );
    assert_eq!(c.fake.refresh_calls(), 1);
}

#[tokio::test(start_paused = true)]
async fn reconnect_resubscribes() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    c.next_state().await;
    c.fake.drop_socket();
    c.wait_status(HaStatus::Unreachable).await;
    advance(Duration::from_millis(999)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    advance(Duration::from_millis(1)).await;
    c.connected_and_subscribed(2).await;
    let ws = c.fake.ws();
    assert_eq!(ws.connects[1] - ws.connects[0], Duration::from_secs(1));
    assert_eq!(ws.subscriptions[1], vec![MP.to_string()]);
    // The new subscription's first state goes out again (a web page that saw `unreachable` gets it back).
    let (id, state, _) = c.next_state().await;
    assert_eq!((id.as_str(), state.as_str()), (MP, "playing"));
}

#[tokio::test(start_paused = true)]
async fn ping_every_30_s_and_no_pong_in_10_s_reconnects() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    advance(Duration::from_secs(29)).await;
    settle().await;
    assert_eq!(c.fake.ws().pings, 0);
    advance(Duration::from_secs(1)).await;
    c.fake
        .wait_until("ping 1 answered", |f| f.ws().pongs == 1)
        .await;
    advance(Duration::from_secs(10)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    assert_eq!(c.status(), HaStatus::Connected);

    c.fake.script(|s| s.answer_pings = false);
    advance(Duration::from_secs(20)).await;
    c.fake.wait_until("ping 2", |f| f.ws().pings == 2).await;
    advance(Duration::from_secs(9)).await;
    settle().await;
    assert_eq!(c.status(), HaStatus::Connected);
    advance(Duration::from_secs(1)).await;
    c.wait_status(HaStatus::Unreachable).await;
    advance(Duration::from_secs(1)).await;
    c.connected_and_subscribed(2).await;
    assert_eq!(c.connects(), 2);
}

#[tokio::test(start_paused = true)]
async fn logout_stops_the_connection() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let r = c
        .app
        .call("DELETE", "/api/v1/ha/session", None, &cookie)
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(c.status(), HaStatus::LoggedOut);
    c.wait_status(HaStatus::LoggedOut).await;
    c.fake
        .wait_until("the socket closed", |f| f.ws().closed == 1)
        .await;
    advance(Duration::from_secs(60)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    assert_eq!(c.status(), HaStatus::LoggedOut);
    let r = c.app.call("GET", "/api/v1/ha", None, &cookie).await;
    assert_eq!(r.json["status"], "logged_out");
}

#[tokio::test(start_paused = true)]
async fn a_login_starts_the_connection() {
    let mut c = start(Setup {
        file: None,
        ..Setup::default()
    })
    .await;
    assert_eq!(c.status(), HaStatus::LoggedOut);
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let body =
        json!({"url": c.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = c
        .app
        .call("POST", "/api/v1/ha/login", Some(body), &cookie)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    c.connected_and_subscribed(1).await;
    assert_eq!(c.connects(), 1);
}

#[tokio::test(start_paused = true)]
async fn call_posts_the_service_with_the_bearer_token() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    let client = c.app.state.ha_client.clone();
    let call = |service: &str, data: Value| ServiceCall {
        domain: "media_player".into(),
        service: service.into(),
        entity_id: MP.into(),
        data,
    };
    assert_eq!(
        client.call(call("media_play_pause", json!({}))).await,
        Ok(())
    );
    assert_eq!(
        client
            .call(call("volume_set", json!({"volume_level": 0.5})))
            .await,
        Ok(())
    );
    let calls = c
        .fake
        .calls_to("/api/services/media_player/media_play_pause");
    assert_eq!(calls[0].body, json!({"entity_id": MP}));
    let calls = c.fake.calls_to("/api/services/media_player/volume_set");
    assert_eq!(calls[0].body, json!({"entity_id": MP, "volume_level": 0.5}));

    // Refused: the status and a short reason, never the body.
    c.fake.script(|s| {
        s.service_status = 400;
        s.service_body = "planted-body-6a1f: Service not found".into();
    });
    match client.call(call("media_next_track", json!({}))).await {
        Err(HaCallError::Refused { status, reason }) => {
            assert_eq!(status, 400);
            assert!(!reason.contains("planted-body-6a1f"), "{reason}");
            assert!(!format!("{:?}", HaCallError::Refused { status, reason }).contains("planted"));
        }
        other => panic!("{other:?}"),
    }
    // A name that isn't a Home Assistant name never reaches it.
    let r = client
        .call(ServiceCall {
            domain: "media_player/../../auth".into(),
            service: "x".into(),
            entity_id: MP.into(),
            data: json!({}),
        })
        .await;
    assert!(matches!(r, Err(HaCallError::Refused { .. })), "{r:?}");
}

#[tokio::test(start_paused = true)]
async fn rest_errors_are_logged_out_unreachable_and_timeout() {
    // Logged out.
    let c = start(Setup {
        file: None,
        ..Setup::default()
    })
    .await;
    let client = c.app.state.ha_client.clone();
    assert_eq!(client.fetch_states().await, Err(HaCallError::LoggedOut));
    let r = client
        .call(ServiceCall {
            domain: "script".into(),
            service: "turn_on".into(),
            entity_id: "script.x".into(),
            data: json!({}),
        })
        .await;
    assert_eq!(r, Err(HaCallError::LoggedOut));

    // A request that gets no answer: a timeout after 10 s.
    let mut script = playing();
    script.states_hang = true;
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    let client = c.app.state.ha_client.clone();
    let fetch = tokio::spawn(async move { client.fetch_states().await });
    c.fake
        .wait_until("the request", |f| f.calls_to("/api/states").len() == 1)
        .await;
    advance(Duration::from_secs(10)).await;
    assert_eq!(
        within("the timeout", fetch).await.unwrap(),
        Err(HaCallError::Timeout)
    );

    // Nothing listens at the session's URL: unreachable.
    let frozen = Frozen::new();
    let dir = temp_dir();
    let listener = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
    let dead = format!("http://{}", listener.local_addr().unwrap());
    drop(listener);
    session_file::write(&dir, &session_at(&dead, FRESH)).unwrap();
    let mut app = TestApp::new();
    app.state = app.state.clone().with_ha(HaState::new(Some(dir), None));
    let mut events = app.state.ha_client.subscribe();
    app.state.start_ha();
    loop {
        let e = within("unreachable", events.recv()).await.unwrap();
        if e == HaEvent::Status(HaStatus::Unreachable) {
            break;
        }
    }
    assert_eq!(
        app.state.ha_client.fetch_states().await,
        Err(HaCallError::Unreachable)
    );
    drop(frozen);
}

#[tokio::test(start_paused = true)]
async fn no_token_in_logs_during_connect_and_refresh() {
    workoutd::ha::log::capture_start();
    let mut script = playing();
    script.auth_invalid = 1;
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    // A refresh before the connect, an auth_invalid with its refresh, the backoff, the connect.
    c.wait_status(HaStatus::Unreachable).await;
    advance(Duration::from_secs(1)).await;
    c.connected_and_subscribed(1).await;
    // A REST 401 with its refresh, a refresh at expiry, a dropped socket and a proxy 403.
    c.fake.expire_access_tokens();
    c.app.state.ha_client.fetch_states().await.unwrap();
    advance(Duration::from_secs(1740)).await;
    c.fake
        .wait_until("the timed refresh", |f| f.refresh_calls() == 4)
        .await;
    c.fake
        .script(|s| s.refresh_answers = VecDeque::from([RefreshAnswer::Html403]));
    c.fake.expire_access_tokens();
    let r = c.app.state.ha_client.fetch_states().await;
    assert_eq!(r, Err(HaCallError::Unreachable));
    c.fake.drop_socket();
    c.wait_status(HaStatus::Unreachable).await;

    let log = workoutd::ha::log::captured().join("\n");
    assert!(log.contains("connected"), "{log}");
    for secret in [
        fake_ha::ACCESS_TOKEN,
        fake_ha::REFRESH_TOKEN,
        "fake-access-token",
        "fake-refresh-token",
    ] {
        assert!(!log.contains(secret), "{secret} in the log");
    }
}

#[tokio::test(start_paused = true)]
async fn invalid_grant_with_the_env_login_logs_in_again_once() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::InvalidGrant]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        env: true,
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::LoggedOut).await;
    c.connected_and_subscribed(1).await;
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 1);
    assert_eq!(
        c.file().unwrap().refresh_token.expose(),
        c.fake.refresh_tokens()[0]
    );

    // A refused env login sets env_error and isn't tried again.
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::InvalidGrant]);
    script.password = "changed-at-home-assistant".into();
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        env: true,
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::LoggedOut).await;
    c.fake
        .wait_until("the env login", |f| {
            !f.calls_to("/auth/login_flow/{id}").is_empty()
        })
        .await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    // The env login reports through the status only: asked again until it has (bounded by `within`).
    let status = within("env_error", async {
        loop {
            let status = c.app.call("GET", "/api/v1/ha", None, &cookie).await.json;
            if status["env_error"] != Value::Null {
                return status;
            }
            real_wait(Duration::from_millis(20)).await;
        }
    })
    .await;
    assert_eq!(status["env_error"], "wrong_login", "{status}");
    assert_eq!(status["status"], "logged_out");
    advance(Duration::from_secs(120)).await;
    settle().await;
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 1);
    assert_eq!(c.connects(), 0);
}
