//! The web app's Home Assistant options, actions and live state (plan 6e, Task 6e-4), against a fake Home Assistant
//! on 127.0.0.1.
//!
//! Time: every test runs on tokio's paused clock with `Frozen` held, so the clock moves only by
//! `tokio::time::advance`; the options cache counts by `AppState.clock` (a `FixedClock`). The tests wait for what the
//! fake saw (`wait_until`) or for the connection's events, never on a fixed sleep.

mod common;

use common::fake_ha::{self, FakeHa, Script};
use common::*;
use futures_util::StreamExt;
use serde_json::{Value, json};
use std::collections::HashMap;
use std::net::SocketAddr;
use std::time::Duration;
use tokio::net::TcpStream;
use tokio::sync::broadcast;
use tokio::time::advance;
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::tungstenite::client::IntoClientRequest;
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream};
use workoutd::api::router;
use workoutd::ids::seed_id;
use workoutd::slices::home_assistant::HaState;
use workoutd::slices::home_assistant::actions::{
    ActionError, RestAlarmStop, RestAlarmTest, WebAction, rest_alarm_stop_call,
    rest_alarm_test_call, to_service_call,
};
use workoutd::slices::home_assistant::client::{EntityStateJson, HaEvent, HaStatus, ServiceCall};
use workoutd::slices::home_assistant::options::{OptionKind, filter_options};
use workoutd::slices::home_assistant::seams::write_session_file;
use workoutd::slices::home_assistant::secret::Secret;
use workoutd::slices::home_assistant::{HaSessionFile, MadeBy};

const MP: &str = "media_player.lr";
/// `WORKOUTD_PUBLIC_URL` of these tests.
const PUBLIC_URL: &str = "http://192.168.8.178:8787";
/// Expires in 30 min: no refresh before the connect.
const FRESH: i64 = T0 + 1_800_000;

struct Ha {
    app: TestApp,
    fake: FakeHa,
    cookie: String,
    events: broadcast::Receiver<HaEvent>,
    _frozen: Frozen,
}

/// A fake whose living room player plays.
fn playing() -> Script {
    Script {
        entities: HashMap::from([(
            MP.to_string(),
            json!({"s": "playing", "a": {"media_title": "Song A", "media_artist": "Band",
                "media_duration": 200, "media_position": 10,
                "media_position_updated_at": "2026-12-24T10:00:00+00:00", "volume_level": 0.4,
                "friendly_name": "Living room"}}),
        )]),
        ..Script::default()
    }
}

/// The server logged in to the fake (a session file there) when `logged_in`, the `ha_settings` record naming `MP`,
/// an account and its cookie, and the connection task started.
async fn start(script: Script, logged_in: bool) -> Ha {
    let frozen = Frozen::new();
    let fake = FakeHa::start(script).await;
    let dir = temp_dir();
    if logged_in {
        let session = HaSessionFile {
            url: fake.url.clone(),
            username: fake_ha::USERNAME.into(),
            access_token: Secret::from(fake_ha::ACCESS_TOKEN),
            refresh_token: Secret::from(fake_ha::REFRESH_TOKEN),
            expires_at_ms: FRESH,
            made_by: MadeBy::Web,
        };
        write_session_file(&dir, &session).unwrap();
    }
    let mut app = TestApp::new();
    app.state = app.state.clone().with_ha(
        HaState::new(app.state.slices.db.clone(), Some(dir), None)
            .allowing_loopback_for_tests()
            .with_public_url(Some(PUBLIC_URL.into())),
    );
    let mut r = rec(
        "ha_settings",
        &seed_id("ha_settings", "main"),
        T0 + 1,
        W_A,
        1,
        json!({"media_player": {"entity_id": MP, "name": "Living room"}}),
    );
    r.seq = None;
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[r]).unwrap();
    let cookie = app.account_cookie().await;
    let events = app.state.ha_client.subscribe();
    app.state.start_ha();
    Ha {
        app,
        fake,
        cookie,
        events,
        _frozen: frozen,
    }
}

async fn connected(script: Script) -> Ha {
    let mut h = start(script, true).await;
    h.wait_status(HaStatus::Connected).await;
    h
}

impl Ha {
    async fn wait_status(&mut self, status: HaStatus) {
        loop {
            if within("an event", self.events.recv()).await.unwrap() == HaEvent::Status(status) {
                return;
            }
        }
    }

    async fn next_state(&mut self) -> HaEvent {
        loop {
            let e = within("an event", self.events.recv()).await.unwrap();
            if matches!(e, HaEvent::State { .. }) {
                return e;
            }
        }
    }

    fn web(&self) -> Auth {
        Auth::Cookie(self.cookie.clone())
    }

    async fn options_owned(&self, kind: &'static str) -> Resp {
        self.options(&format!("kind={kind}")).await
    }

    async fn options(&self, query: &str) -> Resp {
        self.app
            .call(
                "GET",
                &format!("/api/v1/ha/options?{query}"),
                None,
                &self.web(),
            )
            .await
    }

    async fn act(&self, body: Value) -> Resp {
        self.app
            .call("POST", "/api/v1/ha/actions", Some(body), &self.web())
            .await
    }

    async fn rest_alarm_stop(&self, body: Value) -> Resp {
        self.app
            .call(
                "POST",
                "/api/v1/ha/rest-alarm-test/stop",
                Some(body),
                &self.web(),
            )
            .await
    }

    async fn rest_alarm_test(&self, body: Value, host: &str) -> Resp {
        self.app
            .call_with_headers(
                "POST",
                "/api/v1/ha/rest-alarm-test",
                body,
                &self.web(),
                &[("host", host)],
            )
            .await
    }

    /// The service calls the fake got (`/api/services/<domain>/<service>`), with their bodies.
    fn service_calls(&self) -> Vec<(String, Value)> {
        self.fake
            .calls()
            .into_iter()
            .filter(|c| c.path.starts_with("/api/services/"))
            .map(|c| (c.path, c.body))
            .collect()
    }
}

fn action(v: Value) -> WebAction {
    serde_json::from_value(v).unwrap()
}

fn call(domain: &str, service: &str, entity_id: &str, data: Value) -> ServiceCall {
    ServiceCall {
        domain: domain.into(),
        service: service.into(),
        entity_id: entity_id.into(),
        data,
    }
}

// --- the allowlist ---------------------------------------------------------------------------------------------

#[test]
fn volume_maps_to_volume_set_with_the_level() {
    let a = action(
        json!({"action":"media","entity_id":"media_player.lr","command":"volume","volume_pct":45}),
    );
    assert_eq!(
        to_service_call(&a),
        Ok(call(
            "media_player",
            "volume_set",
            "media_player.lr",
            json!({"volume_level": 0.45})
        ))
    );
}

#[test]
fn the_allowlist_is_exactly_the_specs() {
    for (command, service) in [
        ("play_pause", "media_play_pause"),
        ("next", "media_next_track"),
        ("previous", "media_previous_track"),
    ] {
        // `volume_pct` is ignored for these.
        let a = action(json!({"action":"media","entity_id":MP,"command":command,"volume_pct":200}));
        assert_eq!(
            to_service_call(&a),
            Ok(call("media_player", service, MP, Value::Null)),
            "{command}"
        );
    }
    for (entity_id, domain, service) in [
        ("script.workout", "script", "turn_on"),
        ("scene.gym", "scene", "turn_on"),
        ("automation.cool_down", "automation", "trigger"),
        ("button.restart", "button", "press"),
        ("input_button.bell", "input_button", "press"),
    ] {
        let a = action(json!({"action":"trigger","entity_id":entity_id}));
        assert_eq!(
            to_service_call(&a),
            Ok(call(domain, service, entity_id, Value::Null)),
            "{entity_id}"
        );
    }
    for a in [
        json!({"action":"trigger","entity_id":"light.x"}),
        json!({"action":"trigger","entity_id":"lock.front_door"}),
        json!({"action":"trigger","entity_id":"media_player.lr"}),
        json!({"action":"trigger","entity_id":"switch.fan"}),
        json!({"action":"media","entity_id":"script.workout","command":"next"}),
        json!({"action":"media","entity_id":"light.x","command":"volume","volume_pct":10}),
    ] {
        assert_eq!(
            to_service_call(&action(a.clone())),
            Err(ActionError::NotAllowed),
            "{a}"
        );
    }
    for pct in [0u8, 100] {
        let a =
            action(json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":pct}));
        assert!(to_service_call(&a).is_ok(), "{pct}");
    }
    for a in [
        json!({"action":"media","entity_id":MP,"command":"volume"}),
        json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":101}),
    ] {
        assert!(
            matches!(
                to_service_call(&action(a.clone())),
                Err(ActionError::BadAction(_))
            ),
            "{a}"
        );
    }
}

#[tokio::test(start_paused = true)]
async fn an_action_reaches_home_assistant_as_its_service() {
    let h = connected(playing()).await;
    let r = h
        .act(json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":45}))
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    let r = h
        .act(json!({"action":"trigger","entity_id":"script.workout"}))
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(
        h.service_calls(),
        vec![
            (
                "/api/services/media_player/volume_set".to_string(),
                json!({"entity_id": MP, "volume_level": 0.45})
            ),
            (
                "/api/services/script/turn_on".to_string(),
                json!({"entity_id": "script.workout"})
            ),
        ]
    );
}

#[tokio::test(start_paused = true)]
async fn light_turn_on_is_not_allowed() {
    let h = connected(playing()).await;
    workoutd::slices::home_assistant::log::capture_start();
    let long = format!("script.planted{}", "a".repeat(300));
    for entity_id in [
        "light.x",
        "lock.front_door",
        "script.planted\nvalue",
        "script.PLANTED",
        "script.planted/../x",
        "script.planted.twice",
        "scriptplanted",
        "script.",
        ".planted",
        long.as_str(),
    ] {
        let r = h
            .act(json!({"action":"trigger","entity_id":entity_id}))
            .await;
        assert_eq!(
            (r.status, &r.json["error"]),
            (422, &json!("not_allowed")),
            "{entity_id:?}"
        );
        assert!(!r.text.contains("planted"), "{}", r.text);
    }
    let r = h
        .act(json!({"action":"media","entity_id":"media_player.planted\"x","command":"next"}))
        .await;
    assert_eq!((r.status, &r.json["error"]), (422, &json!("not_allowed")));
    assert_eq!(h.service_calls(), vec![], "nothing reached Home Assistant");
    let log = workoutd::slices::home_assistant::log::captured().join("\n");
    assert!(!log.contains("planted"), "{log}");
}

#[tokio::test(start_paused = true)]
async fn a_malformed_action_is_422() {
    let h = connected(playing()).await;
    for (body, code) in [
        (
            json!({"action":"media","entity_id":MP,"command":"volume"}),
            "bad_action",
        ),
        (
            json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":101}),
            "bad_action",
        ),
        (
            json!({"action":"media","entity_id":MP,"command":"stop"}),
            "bad_json",
        ),
        (
            json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":-1}),
            "bad_action",
        ),
        (json!({"action":"media","entity_id":MP}), "bad_json"),
        (
            json!({"action":"call_service","entity_id":"light.x"}),
            "bad_json",
        ),
        (json!({"action":"trigger"}), "bad_json"),
    ] {
        let r = h.act(body.clone()).await;
        assert_eq!((r.status, &r.json["error"]), (422, &json!(code)), "{body}");
    }
    assert_eq!(h.service_calls(), vec![]);
}

#[tokio::test(start_paused = true)]
async fn device_token_is_refused() {
    let h = connected(playing()).await;
    let token = h.app.pair_with_cookie(&h.cookie, "dev").await;
    let device = Auth::Bearer(token);
    let r = h
        .app
        .call("GET", "/api/v1/ha/options?kind=media_player", None, &device)
        .await;
    assert_eq!((r.status, &r.json["error"]), (401, &json!("unauthorized")));
    let body = json!({"action":"trigger","entity_id":"script.workout"});
    let r = h
        .app
        .call("POST", "/api/v1/ha/actions", Some(body.clone()), &device)
        .await;
    assert_eq!((r.status, &r.json["error"]), (401, &json!("unauthorized")));
    let r = h
        .app
        .call("POST", "/api/v1/ha/actions", Some(body), &Auth::None)
        .await;
    assert_eq!(r.status, 401);
    assert_eq!(h.service_calls(), vec![]);
    assert!(h.fake.calls_to("/api/states").is_empty());
}

// --- errors ----------------------------------------------------------------------------------------------------

#[tokio::test(start_paused = true)]
async fn logged_out_is_409() {
    let h = start(playing(), false).await;
    assert_eq!(h.app.state.ha_client.status(), HaStatus::LoggedOut);
    let r = h
        .act(json!({"action":"trigger","entity_id":"script.workout"}))
        .await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (409, &json!("ha_logged_out")),
        "{}",
        r.text
    );
    let r = h.options("kind=media_player").await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (409, &json!("ha_logged_out")),
        "{}",
        r.text
    );
}

#[tokio::test(start_paused = true)]
async fn connecting_is_503() {
    // The socket opens but Home Assistant never says `auth_required`: the status stays `connecting`.
    let gate = std::sync::Arc::new(tokio::sync::Notify::new());
    let script = Script {
        ws_gate: Some(gate.clone()),
        ..playing()
    };
    let h = start(script, true).await;
    h.fake
        .wait_until("the socket", |f| !f.ws().connects.is_empty())
        .await;
    assert_eq!(h.app.state.ha_client.status(), HaStatus::Connecting);
    let r = h
        .act(json!({"action":"trigger","entity_id":"script.workout"}))
        .await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (503, &json!("ha_unreachable")),
        "{}",
        r.text
    );
    let r = h.options("kind=media_player").await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (503, &json!("ha_unreachable")),
        "{}",
        r.text
    );
}

#[tokio::test(start_paused = true)]
async fn a_request_home_assistant_never_answers_is_503_after_10_s() {
    let script = Script {
        states_hang: true,
        ..playing()
    };
    let h = connected(script).await;
    let asked = h.options("kind=light");
    let advanced = async {
        h.fake
            .wait_until("the states request", |f| {
                !f.calls_to("/api/states").is_empty()
            })
            .await;
        advance(Duration::from_secs(10)).await;
    };
    let (r, ()) = within("the reply", async { tokio::join!(asked, advanced) }).await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (503, &json!("ha_unreachable")),
        "{}",
        r.text
    );
}

#[tokio::test(start_paused = true)]
async fn a_refusal_is_502_with_the_reason_only() {
    let script = Script {
        service_status: 500,
        service_body: "planted-body-5e1".into(),
        ..playing()
    };
    let h = connected(script).await;
    let r = h
        .act(json!({"action":"trigger","entity_id":"script.workout"}))
        .await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (502, &json!("ha_refused")),
        "{}",
        r.text
    );
    assert_eq!(r.json["detail"], "Internal Server Error");
    assert!(!r.text.contains("planted"), "{}", r.text);
}

// --- options ---------------------------------------------------------------------------------------------------

fn five_states() -> Value {
    json!([
        {"entity_id": "binary_sensor.hall", "state": "on",
            "attributes": {"device_class": "motion", "friendly_name": "Hall motion"}},
        {"entity_id": "binary_sensor.gym", "state": "off",
            "attributes": {"device_class": "occupancy", "friendly_name": "Gym"}},
        {"entity_id": "binary_sensor.door", "state": "off",
            "attributes": {"device_class": "door", "friendly_name": "Front door"}},
        {"entity_id": "sensor.temp", "state": "21", "attributes": {"device_class": "temperature"}},
        {"entity_id": "light.desk", "state": "on", "attributes": {"friendly_name": "Desk"}},
    ])
}

fn states(v: Value) -> Vec<EntityStateJson> {
    serde_json::from_value(v).unwrap()
}

#[test]
fn presence_from_5_states_is_2() {
    let got = filter_options(&states(five_states()), OptionKind::Presence);
    let got = serde_json::to_value(got).unwrap();
    assert_eq!(
        got,
        json!([
            {"entity_id": "binary_sensor.gym", "name": "Gym", "state": "off"},
            {"entity_id": "binary_sensor.hall", "name": "Hall motion", "state": "on"},
        ])
    );
}

fn many_states() -> Value {
    json!([
        {"entity_id": "media_player.lr", "state": "playing", "attributes": {"friendly_name": "Living room"}},
        {"entity_id": "media_player.kitchen", "state": "off", "attributes": {}},
        {"entity_id": "light.desk", "state": "on", "attributes": {"friendly_name": "desk lamp"}},
        {"entity_id": "light.bed", "state": "off", "attributes": {"friendly_name": "Bed"}},
        {"entity_id": "light.Bad-Id", "state": "off", "attributes": {"friendly_name": "Bad"}},
        {"entity_id": "binary_sensor.room", "state": "on", "attributes": {"device_class": "presence"}},
        {"entity_id": "script.workout", "state": "off", "attributes": {"friendly_name": "Workout music"}},
        {"entity_id": "scene.gym", "state": "unknown", "attributes": {"friendly_name": "Gym lights"}},
        {"entity_id": "automation.cool_down", "state": "on", "attributes": {"friendly_name": "Cool down"}},
        {"entity_id": "button.restart", "state": "unknown", "attributes": {"friendly_name": "Restart"}},
        {"entity_id": "input_button.bell", "state": "unknown", "attributes": {"friendly_name": "Bell"}},
        {"entity_id": "switch.fan", "state": "off", "attributes": {"friendly_name": "Fan"}},
        {"entity_id": "tts.piper", "state": "unknown", "attributes": {"friendly_name": "Piper"}},
        {"entity_id": "tts.google_en", "state": "unknown", "attributes": {}},
    ])
}

#[test]
fn each_kind_lists_its_entities_by_name() {
    let s = states(many_states());
    let ids = |kind| {
        filter_options(&s, kind)
            .into_iter()
            .map(|o| (o.entity_id, o.name))
            .collect::<Vec<_>>()
    };
    let pairs = |v: &[(&str, &str)]| {
        v.iter()
            .map(|(a, b)| (a.to_string(), b.to_string()))
            .collect::<Vec<_>>()
    };
    // No `friendly_name`: the name is the entity id. Sorted by name, case ignored.
    assert_eq!(
        ids(OptionKind::MediaPlayer),
        pairs(&[
            ("media_player.lr", "Living room"),
            ("media_player.kitchen", "media_player.kitchen")
        ])
    );
    assert_eq!(
        ids(OptionKind::Light),
        pairs(&[("light.bed", "Bed"), ("light.desk", "desk lamp")])
    );
    assert_eq!(
        ids(OptionKind::Presence),
        pairs(&[("binary_sensor.room", "binary_sensor.room")])
    );
    assert_eq!(
        ids(OptionKind::Action),
        pairs(&[
            ("input_button.bell", "Bell"),
            ("automation.cool_down", "Cool down"),
            ("scene.gym", "Gym lights"),
            ("button.restart", "Restart"),
            ("script.workout", "Workout music"),
        ])
    );
}

fn services() -> Value {
    json!([
        {"domain": "light", "services": {"turn_on": {"fields": {}}}},
        {"domain": "notify", "services": {"notify": {}, "mobile_app_phone": {"name": "Send", "fields": {}},
            "Bad-Name": {}}},
    ])
}

#[tokio::test(start_paused = true)]
async fn options_over_http_for_every_kind() {
    let script = Script {
        states: many_states(),
        services: services(),
        ..playing()
    };
    let h = connected(script).await;
    let r = h.options("kind=media_player").await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(
        r.json,
        json!({"options": [
            {"entity_id": "media_player.lr", "name": "Living room", "state": "playing"},
            {"entity_id": "media_player.kitchen", "name": "media_player.kitchen", "state": "off"},
        ], "fetched_at_ms": T0})
    );
    for (kind, n) in [("light", 2), ("presence", 1), ("action", 5)] {
        let r = h.options(&format!("kind={kind}")).await;
        assert_eq!(r.status, 200, "{}", r.text);
        assert_eq!(
            r.json["options"].as_array().unwrap().len(),
            n,
            "{kind}: {}",
            r.text
        );
    }
    // Notify comes from `/api/services`: `notify.<service>`, named by the service, state null.
    let r = h.options("kind=notify").await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(
        r.json,
        json!({"options": [
            {"entity_id": "notify.mobile_app_phone", "name": "mobile_app_phone", "state": null},
            {"entity_id": "notify.notify", "name": "notify", "state": null},
        ], "fetched_at_ms": T0})
    );
    // tts listed the Speaker rest alarm's voice until it played the rest alarm sound (2026-12-28).
    for bad in ["kind=switch", "kind=", "", "kind=Light", "kind=tts"] {
        let r = h.options(bad).await;
        assert_eq!(
            (r.status, &r.json["error"]),
            (400, &json!("bad_kind")),
            "{bad}: {}",
            r.text
        );
    }
}

#[tokio::test(start_paused = true)]
async fn options_are_cached_60_s_or_until_refresh() {
    let script = Script {
        states: five_states(),
        services: services(),
        ..playing()
    };
    let h = connected(script).await;
    let fetches = || h.fake.calls_to("/api/states").len();
    let r = h.options("kind=presence").await;
    assert_eq!(
        (r.status, r.json["fetched_at_ms"].as_i64()),
        (200, Some(T0))
    );
    assert_eq!(fetches(), 1);
    // Another kind reads the same cached states.
    h.app.clock.set(T0 + 59_999);
    assert_eq!(h.options("kind=light").await.json["fetched_at_ms"], T0);
    assert_eq!(fetches(), 1);
    // `refresh=1` fetches again.
    h.app.clock.set(T0 + 30_000);
    let r = h.options("kind=presence&refresh=1").await;
    assert_eq!(r.json["fetched_at_ms"], T0 + 30_000);
    assert_eq!(fetches(), 2);
    // 60 s after that fetch, the cache is stale.
    h.app.clock.set(T0 + 90_000);
    let r = h.options("kind=presence").await;
    assert_eq!(r.json["fetched_at_ms"], T0 + 90_000);
    assert_eq!(fetches(), 3);
    // Notify has its own cache, of `/api/services`.
    assert_eq!(h.options("kind=notify").await.status, 200);
    assert_eq!(h.options("kind=notify").await.status, 200);
    assert_eq!(h.fake.calls_to("/api/services").len(), 1);
    // Its `refresh=1` too fetches again once the last fetch is 5 s old.
    h.app.clock.set(T0 + 95_000);
    assert_eq!(h.options("kind=notify&refresh=1").await.status, 200);
    assert_eq!(h.fake.calls_to("/api/services").len(), 2);
    assert_eq!(fetches(), 3);
}

#[tokio::test(start_paused = true)]
async fn a_new_login_does_not_see_the_old_logins_options() {
    let script = Script {
        states: five_states(),
        ..playing()
    };
    let mut h = connected(script).await;
    assert_eq!(h.options("kind=presence").await.status, 200);
    let r = h
        .app
        .call("DELETE", "/api/v1/ha/session", None, &h.web())
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    h.wait_status(HaStatus::LoggedOut).await;
    let r = h.options("kind=presence").await;
    assert_eq!((r.status, &r.json["error"]), (409, &json!("ha_logged_out")));
    let login =
        json!({"url": h.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = h
        .app
        .call("POST", "/api/v1/ha/login", Some(login), &h.web())
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    h.wait_status(HaStatus::Connected).await;
    // Within the 60 s, but another session: fetched again.
    assert_eq!(h.options("kind=presence").await.status, 200);
    assert_eq!(h.fake.calls_to("/api/states").len(), 2);
}

// --- live state on the changes channel -------------------------------------------------------------------------

type Ws = WebSocketStream<MaybeTlsStream<TcpStream>>;

async fn serve(app: &TestApp) -> SocketAddr {
    let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    let router = router(app.state.clone());
    tokio::spawn(async move { axum::serve(listener, router).await.unwrap() });
    addr
}

async fn open(addr: SocketAddr, headers: &[(&'static str, String)]) -> Ws {
    let mut req = format!("ws://{addr}/api/v1/stream")
        .into_client_request()
        .unwrap();
    for (name, value) in headers {
        req.headers_mut().insert(*name, value.parse().unwrap());
    }
    within("the upgrade", tokio_tungstenite::connect_async(req))
        .await
        .unwrap()
        .0
}

/// The next text message, passing over pings and pongs.
async fn text(ws: &mut Ws) -> Value {
    loop {
        match within("a message", ws.next()).await {
            Some(Ok(Message::Ping(_) | Message::Pong(_))) => {}
            Some(Ok(Message::Text(t))) => {
                assert!(t.len() <= 1024, "{t}");
                return serde_json::from_str(&t).unwrap();
            }
            other => panic!("expected a message, got {other:?}"),
        }
    }
}

fn max_no(app: &TestApp) -> i64 {
    app.state.slices.records.max_change_no().unwrap()
}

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

fn changes(app: &TestApp) -> Value {
    json!({"type": "changes", "change_no": max_no(app), "server_time_ms": T0})
}

fn ha_state(title: &str) -> Value {
    json!({"type": "ha_state", "entity_id": MP, "state": "playing", "attributes": {
        "media_title": title, "media_artist": "Band", "media_duration": 200, "media_position": 10,
        "media_position_updated_at": "2026-12-24T10:00:00+00:00", "volume_level": 0.4}})
}

#[tokio::test(start_paused = true)]
async fn a_web_stream_gets_ha_state_and_a_device_stream_never_does() {
    let mut h = connected(playing()).await;
    h.next_state().await;
    let token = h.app.pair_with_cookie(&h.cookie, "dev").await;
    let addr = serve(&h.app).await;

    // A web client that joins mid-way gets the status and the player's state at once (R23), then `changes`.
    let mut web = open(
        addr,
        &[
            ("cookie", h.cookie.clone()),
            ("origin", format!("http://{addr}")),
        ],
    )
    .await;
    assert_eq!(
        text(&mut web).await,
        json!({"type": "ha_status", "status": "connected"})
    );
    assert_eq!(text(&mut web).await, ha_state("Song A"));
    assert_eq!(text(&mut web).await, changes(&h.app));
    let mut device = open(addr, &[("authorization", format!("Bearer {token}"))]).await;
    assert_eq!(text(&mut device).await, changes(&h.app));

    h.fake
        .push_change(MP, json!({"+": {"a": {"media_title": "Song B"}}}));
    assert_eq!(text(&mut web).await, ha_state("Song B"));

    // Home Assistant restarts: the web stream hears the status, then the state again after the reconnect.
    h.fake.drop_socket();
    assert_eq!(
        text(&mut web).await,
        json!({"type": "ha_status", "status": "unreachable"})
    );
    advance(Duration::from_secs(1)).await;
    assert_eq!(
        text(&mut web).await,
        json!({"type": "ha_status", "status": "connecting"})
    );
    assert_eq!(
        text(&mut web).await,
        json!({"type": "ha_status", "status": "connected"})
    );
    // The new subscription's first state (the fake's, as Home Assistant would send after its restart).
    assert_eq!(text(&mut web).await, ha_state("Song A"));

    // The device stream's next messages are `changes` only: a Home Assistant frame queued for it would come before
    // the second one (the 200 ms gap holds `changes` back, nothing holds the other).
    for n in 1..=2 {
        commit(&h.app, n);
        advance(Duration::from_millis(250)).await;
        assert_eq!(text(&mut device).await, changes(&h.app), "{n}");
    }
}

#[tokio::test(start_paused = true)]
async fn a_web_stream_opened_while_logged_out_says_so() {
    let h = start(playing(), false).await;
    let addr = serve(&h.app).await;
    let mut web = open(
        addr,
        &[
            ("cookie", h.cookie.clone()),
            ("origin", format!("http://{addr}")),
        ],
    )
    .await;
    assert_eq!(
        text(&mut web).await,
        json!({"type": "ha_status", "status": "logged_out"})
    );
    assert_eq!(text(&mut web).await, changes(&h.app));
}

/// Security review S1: an action waits in the connection task's queue; the web session that sent it ends meanwhile.
/// The task checks the session again just before sending: nothing is sent, and the reply is 401.
#[tokio::test(start_paused = true)]
async fn an_action_queued_when_its_web_session_ends_is_never_sent() {
    let script = Script {
        states_hang: true,
        ..playing()
    };
    let h = connected(script).await;
    let client = h.app.state.ha_client.clone();
    // t = 0: a fetch that hangs holds the task until its own timeout at t = 10.
    let hung = tokio::spawn({
        let client = client.clone();
        async move { client.fetch_states().await }
    });
    h.fake
        .wait_until("the hung request", |f| f.calls_to("/api/states").len() == 1)
        .await;
    // t = 1: the action is checked (the session is alive) and queued; its caller would give up at t = 11.
    advance(Duration::from_secs(1)).await;
    let request = axum::http::Request::builder()
        .method("POST")
        .uri("/api/v1/ha/actions")
        .header("content-type", "application/json")
        .header("cookie", h.cookie.as_str())
        .body(axum::body::Body::from(
            json!({"action": "trigger", "entity_id": "script.workout"}).to_string(),
        ))
        .unwrap();
    let action = tokio::spawn(tower::ServiceExt::oneshot(
        router(h.app.state.clone()),
        request,
    ));
    within("the action queued", async {
        while client.queued_commands() == 0 {
            tokio::task::yield_now().await;
        }
    })
    .await;
    let r = h.app.call("POST", "/api/v1/logout", None, &h.web()).await;
    assert_eq!(r.status, 204, "{}", r.text);
    // t = 10: the task is free and takes the action.
    advance(Duration::from_secs(9)).await;
    assert!(within("the hung fetch", hung).await.unwrap().is_err());
    let reply = within("the action", action).await.unwrap().unwrap();
    assert_eq!(reply.status().as_u16(), 401);
    // A fetch after it is served after it, so by its answer the action had its turn.
    h.fake.script(|s| s.states_hang = false);
    assert!(within("the fetch", client.fetch_states()).await.is_ok());
    assert_eq!(h.service_calls(), vec![], "nothing reached Home Assistant");
}

/// Code review 2026-12-29, as S1 for actions: a STOP TEST waits in the connection task's queue while its web session
/// ends. Nothing is sent, and the reply is 401.
#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_stop_queued_when_its_web_session_ends_is_never_sent() {
    let script = Script {
        states_hang: true,
        ..playing()
    };
    let h = connected(script).await;
    let client = h.app.state.ha_client.clone();
    let hung = tokio::spawn({
        let client = client.clone();
        async move { client.fetch_states().await }
    });
    h.fake
        .wait_until("the hung request", |f| f.calls_to("/api/states").len() == 1)
        .await;
    advance(Duration::from_secs(1)).await;
    let request = axum::http::Request::builder()
        .method("POST")
        .uri("/api/v1/ha/rest-alarm-test/stop")
        .header("content-type", "application/json")
        .header("cookie", h.cookie.as_str())
        .body(axum::body::Body::from(
            json!({"entity_ids": [MP]}).to_string(),
        ))
        .unwrap();
    let stop = tokio::spawn(tower::ServiceExt::oneshot(
        router(h.app.state.clone()),
        request,
    ));
    within("the stop queued", async {
        while client.queued_commands() == 0 {
            tokio::task::yield_now().await;
        }
    })
    .await;
    let r = h.app.call("POST", "/api/v1/logout", None, &h.web()).await;
    assert_eq!(r.status, 204, "{}", r.text);
    advance(Duration::from_secs(9)).await;
    assert!(within("the hung fetch", hung).await.unwrap().is_err());
    let reply = within("the stop", stop).await.unwrap().unwrap();
    assert_eq!(reply.status().as_u16(), 401);
    h.fake.script(|s| s.states_hang = false);
    assert!(within("the fetch", client.fetch_states()).await.is_ok());
    assert_eq!(h.service_calls(), vec![], "nothing reached Home Assistant");
}

/// Task review M2: `volume_pct` is read only for `volume`; for another command any value is ignored.
#[tokio::test(start_paused = true)]
async fn volume_pct_is_ignored_unless_the_command_is_volume() {
    let h = connected(playing()).await;
    for pct in [json!(300), json!(-1), json!(1.5), json!("x"), json!(null)] {
        let r = h
            .act(json!({"action":"media","entity_id":MP,"command":"next","volume_pct":pct}))
            .await;
        assert_eq!(r.status, 204, "{pct}: {}", r.text);
    }
    assert_eq!(h.service_calls().len(), 5);
    assert!(h.service_calls().iter().all(|(path, body)| {
        path == "/api/services/media_player/media_next_track" && *body == json!({"entity_id": MP})
    }));
    for pct in [
        json!(300),
        json!(-1),
        json!(1.5),
        json!("x"),
        json!(null),
        json!(101),
    ] {
        let r = h
            .act(json!({"action":"media","entity_id":MP,"command":"volume","volume_pct":pct}))
            .await;
        assert_eq!(
            (r.status, &r.json["error"]),
            (422, &json!("bad_action")),
            "{pct}"
        );
    }
    assert_eq!(h.service_calls().len(), 5);
}

/// Task review I1: options use the same 503 as the actions while not connected, even with a list cached.
#[tokio::test(start_paused = true)]
async fn options_while_unreachable_are_503_even_when_cached() {
    let script = Script {
        states: five_states(),
        ..playing()
    };
    let mut h = connected(script).await;
    assert_eq!(h.options("kind=presence").await.status, 200);
    h.fake.drop_socket();
    h.wait_status(HaStatus::Unreachable).await;
    let r = h.options("kind=presence").await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (503, &json!("ha_unreachable")),
        "{}",
        r.text
    );
    assert_eq!(h.fake.calls_to("/api/states").len(), 1);
}

/// Task review M5: a `refresh=1` within 5 s of the last fetch is served from the cache.
#[tokio::test(start_paused = true)]
async fn a_refresh_within_5_s_of_the_last_fetch_is_cached() {
    let script = Script {
        states: five_states(),
        ..playing()
    };
    let h = connected(script).await;
    let fetches = || h.fake.calls_to("/api/states").len();
    assert_eq!(
        h.options("kind=presence&refresh=1").await.json["fetched_at_ms"],
        T0
    );
    h.app.clock.set(T0 + 4_999);
    assert_eq!(
        h.options("kind=presence&refresh=1").await.json["fetched_at_ms"],
        T0
    );
    assert_eq!(fetches(), 1);
    h.app.clock.set(T0 + 5_000);
    let r = h.options("kind=presence&refresh=1").await;
    assert_eq!(r.json["fetched_at_ms"], T0 + 5_000);
    assert_eq!(fetches(), 2);
}

/// Task review M5: two requests that miss at once fetch once; the second waits for the first's list.
#[tokio::test(start_paused = true)]
async fn misses_at_once_fetch_once() {
    let script = Script {
        states: five_states(),
        ..playing()
    };
    let h = connected(script).await;
    let (a, b) = within("both", async {
        tokio::join!(h.options("kind=presence"), h.options("kind=light"))
    })
    .await;
    assert_eq!((a.status, b.status), (200, 200), "{} {}", a.text, b.text);
    assert_eq!(b.json["options"][0]["entity_id"], "light.desk");
    assert_eq!(h.fake.calls_to("/api/states").len(), 1);
}

/// Task review M6: an entity id listed twice is listed once (the first), whatever the names sort to.
#[test]
fn an_entity_id_listed_twice_is_listed_once() {
    let s = states(json!([
        {"entity_id": "light.desk", "state": "on", "attributes": {"friendly_name": "A desk"}},
        {"entity_id": "light.m", "state": "on", "attributes": {"friendly_name": "M"}},
        {"entity_id": "light.desk", "state": "off", "attributes": {"friendly_name": "Z desk"}},
    ]));
    let got: Vec<_> = filter_options(&s, OptionKind::Light)
        .into_iter()
        .map(|o| (o.entity_id, o.name))
        .collect();
    assert_eq!(
        got,
        vec![
            ("light.desk".to_string(), "A desk".to_string()),
            ("light.m".to_string(), "M".to_string())
        ]
    );
}

/// Security review S2: requests against a Home Assistant that never answers all end within the 10 s, with one
/// fetch between them; the failure is shared for 5 s, so they don't queue up retrying one by one.
#[tokio::test(start_paused = true)]
async fn options_against_a_hung_home_assistant_time_out_together_with_one_fetch() {
    let script = Script {
        states: five_states(),
        states_hang: true,
        ..playing()
    };
    let h = connected(script).await;
    let asked = futures_util::future::join_all(
        ["presence", "light", "media_player", "action"].map(|k| h.options_owned(k)),
    );
    let advanced = async {
        h.fake
            .wait_until("the states request", |f| {
                !f.calls_to("/api/states").is_empty()
            })
            .await;
        advance(Duration::from_secs(10)).await;
    };
    let (replies, ()) = within("the replies", async { tokio::join!(asked, advanced) }).await;
    for r in &replies {
        assert_eq!(
            (r.status, &r.json["error"]),
            (503, &json!("ha_unreachable")),
            "{}",
            r.text
        );
    }
    // A request now gets the shared failure, without a fetch.
    let r = within("the shared failure", h.options("kind=light&refresh=1")).await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (503, &json!("ha_unreachable")),
        "{}",
        r.text
    );
    assert_eq!(h.fake.calls_to("/api/states").len(), 1);
    // 5 s later it is tried again.
    h.fake.script(|s| s.states_hang = false);
    h.app.clock.set(T0 + 5_000);
    assert_eq!(h.options("kind=light").await.status, 200);
    assert_eq!(h.fake.calls_to("/api/states").len(), 2);
}

/// Security review S2: the web session is checked again after the fetch; one that ended meanwhile gets 401.
#[tokio::test(start_paused = true)]
async fn options_for_a_web_session_that_ended_during_the_fetch_are_401() {
    let gate = std::sync::Arc::new(tokio::sync::Notify::new());
    let script = Script {
        states: five_states(),
        states_gate: Some(gate.clone()),
        ..playing()
    };
    let h = connected(script).await;
    let request = axum::http::Request::builder()
        .uri("/api/v1/ha/options?kind=presence")
        .header("cookie", h.cookie.as_str())
        .body(axum::body::Body::empty())
        .unwrap();
    let asked = tokio::spawn(tower::ServiceExt::oneshot(
        router(h.app.state.clone()),
        request,
    ));
    h.fake
        .wait_until("the states request", |f| {
            f.calls_to("/api/states").len() == 1
        })
        .await;
    let r = h.app.call("POST", "/api/v1/logout", None, &h.web()).await;
    assert_eq!(r.status, 204, "{}", r.text);
    gate.notify_one();
    let reply = within("the options", asked).await.unwrap().unwrap();
    assert_eq!(reply.status().as_u16(), 401);
}

#[test]
fn the_rest_alarm_test_is_one_play_media_of_this_servers_sound() {
    let test = |entity_id: &str, sound: &str, seconds: u32| RestAlarmTest {
        entity_ids: None,
        entity_id: Some(entity_id.into()),
        sound: sound.into(),
        seconds,
    };
    assert_eq!(
        rest_alarm_test_call(&test(MP, "triple_beep", 10), PUBLIC_URL),
        Ok(ServiceCall {
            domain: "media_player".into(),
            service: "play_media".into(),
            entity_id: MP.into(),
            data: json!({
                "media_content_id": "http://192.168.8.178:8787/api/v1/sounds/triple_beep/10.wav",
                "media_content_type": "music",
                "announce": true,
            }),
        })
    );
    assert_eq!(
        rest_alarm_test_call(&test("script.x", "bell", 5), PUBLIC_URL),
        Err(ActionError::NotAllowed)
    );
    for (sound, seconds) in [
        ("off", 5),
        ("gong", 5),
        ("Bell", 5),
        ("bell/../../x", 5),
        ("bell?x=", 5),
        ("bell", 0),
        ("bell", 31),
    ] {
        assert!(
            matches!(
                rest_alarm_test_call(&test(MP, sound, seconds), PUBLIC_URL),
                Err(ActionError::BadAction(_))
            ),
            "{sound} {seconds}"
        );
    }
}

/// GLOSSARY "Alarm speaker": several, in one play_media naming them all; the list wins over an older single id.
#[test]
fn the_rest_alarm_test_names_every_alarm_speaker_in_one_call() {
    let several = |ids: &[&str]| RestAlarmTest {
        entity_ids: Some(ids.iter().map(|id| id.to_string()).collect()),
        entity_id: Some("media_player.old".into()),
        sound: "bell".into(),
        seconds: 5,
    };
    let call = rest_alarm_test_call(&several(&[MP, "media_player.kitchen"]), PUBLIC_URL).unwrap();
    assert_eq!(
        call.entity_id.to_json(),
        json!([MP, "media_player.kitchen"])
    );
    assert_eq!(
        rest_alarm_test_call(&several(&[MP]), PUBLIC_URL)
            .unwrap()
            .entity_id
            .to_json(),
        json!(MP),
        "one is sent as a string, as before"
    );
    let nine: Vec<String> = (0..9).map(|i| format!("media_player.s{i}")).collect();
    let nine: Vec<&str> = nine.iter().map(String::as_str).collect();
    for ids in [&[][..], &[MP, MP][..], &nine[..]] {
        assert_eq!(
            rest_alarm_test_call(&several(ids), PUBLIC_URL),
            Err(ActionError::BadIds),
            "{ids:?}"
        );
    }
    assert_eq!(
        rest_alarm_test_call(&several(&[MP, "light.x"]), PUBLIC_URL),
        Err(ActionError::NotAllowed)
    );
    let none = RestAlarmTest {
        entity_ids: None,
        entity_id: None,
        sound: "bell".into(),
        seconds: 5,
    };
    assert_eq!(
        rest_alarm_test_call(&none, PUBLIC_URL),
        Err(ActionError::BadIds)
    );
    // STOP TEST: one media_stop on them all, nothing else.
    let stop = |ids: &[&str]| RestAlarmStop {
        entity_ids: ids.iter().map(|id| id.to_string()).collect(),
    };
    assert_eq!(
        rest_alarm_stop_call(&stop(&[MP, "media_player.kitchen"])),
        Ok(ServiceCall {
            domain: "media_player".into(),
            service: "media_stop".into(),
            entity_id: vec![MP.to_string(), "media_player.kitchen".to_string()].into(),
            data: Value::Null,
        })
    );
    assert_eq!(
        rest_alarm_stop_call(&stop(&["script.x"])),
        Err(ActionError::NotAllowed)
    );
    assert_eq!(rest_alarm_stop_call(&stop(&[])), Err(ActionError::BadIds));
}

#[tokio::test(start_paused = true)]
async fn the_rest_alarm_test_plays_on_several_speakers_and_stop_test_stops_them() {
    let h = connected(playing()).await;
    let ids = json!([MP, "media_player.kitchen"]);
    let r = h
        .rest_alarm_test(
            json!({"entity_ids": ids, "sound": "chime", "seconds": 10}),
            "10.0.0.2",
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    // No rate limit on a stop: right after the test.
    let r = h.rest_alarm_stop(json!({"entity_ids": ids})).await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(
        h.service_calls(),
        vec![
            (
                "/api/services/media_player/play_media".to_string(),
                json!({
                    "entity_id": ids,
                    "media_content_id": "http://192.168.8.178:8787/api/v1/sounds/chime/10.wav",
                    "media_content_type": "music",
                    "announce": true,
                })
            ),
            (
                "/api/services/media_player/media_stop".to_string(),
                json!({"entity_id": ids})
            ),
        ]
    );
    for (body, code) in [
        (json!({"entity_ids": ["light.x"]}), "not_allowed"),
        (json!({"entity_ids": []}), "bad_json"),
        (json!({"entity_ids": [MP, MP]}), "bad_json"),
        (json!({"entity_id": MP}), "bad_json"),
        // Code review 2026-12-29: 9 is past MAX_ALARM_SPEAKERS.
        (
            json!({"entity_ids": (0..9).map(|i| format!("media_player.s{i}")).collect::<Vec<_>>()}),
            "bad_json",
        ),
    ] {
        let r = h.rest_alarm_stop(body.clone()).await;
        assert_eq!((r.status, &r.json["error"]), (422, &json!(code)), "{body}");
    }
    assert_eq!(h.service_calls().len(), 2, "a refused stop reaches nothing");
    // No cookie: 401 (code review 2026-12-29).
    let r = h
        .app
        .call(
            "POST",
            "/api/v1/ha/rest-alarm-test/stop",
            Some(json!({"entity_ids": [MP]})),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 401, "{}", r.text);
    // A device token is not a web session.
    let token = h.app.pair_with_cookie(&h.cookie, "Board").await;
    let r = h
        .app
        .call(
            "POST",
            "/api/v1/ha/rest-alarm-test/stop",
            Some(json!({"entity_ids": [MP]})),
            &Auth::Bearer(token),
        )
        .await;
    assert_eq!(r.status, 401);
}

#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_stop_while_logged_out_says_so() {
    let h = start(playing(), false).await;
    let r = h.rest_alarm_stop(json!({"entity_ids": [MP]})).await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (409, &json!("ha_logged_out")),
        "{}",
        r.text
    );
}

#[tokio::test(start_paused = true)]
async fn the_rest_alarm_test_plays_the_sound_once_per_3_s() {
    let h = connected(playing()).await;
    let body = json!({"entity_id": MP, "sound": "bell", "seconds": 10});
    // The request's Host is never used: the sound comes from WORKOUTD_PUBLIC_URL.
    let r = h.rest_alarm_test(body.clone(), "evil.lan:8080").await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(
        h.service_calls(),
        vec![(
            "/api/services/media_player/play_media".to_string(),
            json!({
                "entity_id": MP,
                "media_content_id": "http://192.168.8.178:8787/api/v1/sounds/bell/10.wav",
                "media_content_type": "music",
                "announce": true,
            })
        )]
    );
    let r = h.rest_alarm_test(body.clone(), "192.168.8.178:8787").await;
    assert_eq!((r.status, &r.json["error"]), (429, &json!("rate_limited")));
    h.app.clock.set(T0 + 3_000);
    let r = h.rest_alarm_test(body, "localhost:8787").await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(h.service_calls().len(), 2);
    assert!(h.service_calls().iter().all(|(_, b)| {
        b["media_content_id"]
            .as_str()
            .unwrap()
            .starts_with("http://192.168.8.178:8787/")
    }));
}

#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_that_cant_be_played_is_refused_before_home_assistant() {
    let h = connected(playing()).await;
    for (body, code) in [
        (
            json!({"entity_id": "light.x", "sound": "bell", "seconds": 10}),
            "not_allowed",
        ),
        (
            json!({"entity_id": MP, "sound": "off", "seconds": 10}),
            "bad_action",
        ),
        (
            json!({"entity_id": MP, "sound": "../health", "seconds": 10}),
            "bad_action",
        ),
        (json!({"entity_id": MP, "sound": "bell"}), "bad_json"),
        (json!({"sound": "bell", "seconds": 10}), "bad_json"),
        (
            json!({"entity_ids": [MP, MP], "sound": "bell", "seconds": 10}),
            "bad_json",
        ),
        (
            json!({"entity_ids": [MP, "light.x"], "sound": "bell", "seconds": 10}),
            "not_allowed",
        ),
    ] {
        let r = h.rest_alarm_test(body.clone(), "10.0.0.2").await;
        assert_eq!((r.status, &r.json["error"]), (422, &json!(code)), "{body}");
    }
    assert_eq!(h.service_calls(), vec![], "nothing reached Home Assistant");
    // A device token is not a web session.
    let token = h.app.pair_with_cookie(&h.cookie, "Board").await;
    let r = h
        .app
        .call_with_headers(
            "POST",
            "/api/v1/ha/rest-alarm-test",
            json!({"entity_id": MP, "sound": "bell", "seconds": 10}),
            &Auth::Bearer(token),
            &[("host", "10.0.0.2")],
        )
        .await;
    assert_eq!(r.status, 401);
}

#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_without_a_public_url_says_so() {
    let mut h = connected(playing()).await;
    let ha = HaState::new(h.app.state.slices.db.clone(), None, None).with_public_url(None);
    assert_eq!(ha.public_url, None);
    h.app.state = h.app.state.clone().with_ha(ha);
    let r = h
        .rest_alarm_test(
            json!({"entity_id": MP, "sound": "chime", "seconds": 5}),
            "192.168.8.178:8787",
        )
        .await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (409, &json!("no_public_url")),
        "{}",
        r.text
    );
    assert_eq!(h.service_calls(), vec![]);
}
#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_while_logged_out_says_so() {
    let h = start(playing(), false).await;
    // Twice at once: one not run gives its 3 s back, so the second is not 429.
    for _ in 0..2 {
        let r = h
            .rest_alarm_test(
                json!({"entity_id": MP, "sound": "chime", "seconds": 5}),
                "10.0.0.2",
            )
            .await;
        assert_eq!(
            (r.status, &r.json["error"]),
            (409, &json!("ha_logged_out")),
            "{}",
            r.text
        );
    }
}

/// A call Home Assistant got and refused keeps its 3 s (it was sent); only an unsent one gives them back.
#[tokio::test(start_paused = true)]
async fn a_rest_alarm_test_that_reached_home_assistant_keeps_its_slot() {
    let script = Script {
        service_status: 500,
        ..playing()
    };
    let h = connected(script).await;
    let body = json!({"entity_id": MP, "sound": "chime", "seconds": 5});
    let r = h.rest_alarm_test(body.clone(), "10.0.0.2").await;
    assert_eq!(
        (r.status, &r.json["error"]),
        (502, &json!("ha_refused")),
        "{}",
        r.text
    );
    let r = h.rest_alarm_test(body, "10.0.0.2").await;
    assert_eq!((r.status, &r.json["error"]), (429, &json!("rate_limited")));
}
