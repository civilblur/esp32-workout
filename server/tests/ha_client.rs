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
use std::sync::Arc;
use std::time::Duration;
use tokio::sync::{Notify, broadcast};
use tokio::time::advance;
use workoutd::ids::seed_id;
use workoutd::slices::home_assistant::client::{
    HaCallError, HaEvent, HaStatus, ServiceCall, ServiceDomainJson,
};
use workoutd::slices::home_assistant::seams::{read_session_file, write_session_file};
use workoutd::slices::home_assistant::secret::Secret;
use workoutd::slices::home_assistant::{HaEnvLogin, HaState};
use workoutd::slices::home_assistant::{HaSessionFile, MadeBy};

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
    /// The session file names the fake as `localhost` (a name that resolves to loopback) instead of 127.0.0.1.
    file_at_localhost: bool,
    /// Without the test escape: loopback is refused as in production.
    production_addresses: bool,
    /// The session file is a web login's (of `WEB_USER`), not the env login's.
    file_by_web: bool,
    /// The env login as if it had already failed with this code.
    env_error: Option<&'static str>,
}

/// The user of a web login made over the env login (`Setup::file_by_web`).
const WEB_USER: &str = "web-user";

impl Default for Setup {
    fn default() -> Self {
        Setup {
            script: playing(),
            file: Some(FRESH),
            player: Some(MP),
            env: false,
            file_at_localhost: false,
            production_addresses: false,
            file_by_web: false,
            env_error: None,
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
        made_by: MadeBy::Env,
    }
}

async fn start(s: Setup) -> Conn {
    let frozen = Frozen::new();
    let fake = FakeHa::start(s.script).await;
    let dir = temp_dir();
    if let Some(expires) = s.file {
        let url = if s.file_at_localhost {
            fake.url.replace("127.0.0.1", "localhost")
        } else {
            fake.url.clone()
        };
        let mut file = session_at(&url, expires);
        if s.file_by_web {
            file.made_by = MadeBy::Web;
            file.username = WEB_USER.into();
        }
        write_session_file(&dir, &file).unwrap();
    }
    let env = s.env.then(|| HaEnvLogin {
        url: fake.url.clone(),
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    });
    let mut app = TestApp::new();
    let mut ha = HaState::new(app.state.slices.db.clone(), Some(dir.clone()), env);
    if let Some(code) = s.env_error {
        ha = ha.with_env_error_for_tests(code);
    }
    if !s.production_addresses {
        ha = ha.allowing_loopback_for_tests();
    }
    app.state = app.state.clone().with_ha(ha);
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
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[r]).unwrap();
}

/// Writes the `ha_settings` record with a media player and a volume control (version `n`).
fn set_player_and_volume(app: &TestApp, player: &str, volume: Value, n: i64) {
    let data =
        json!({"media_player": {"entity_id": player, "name": "Speaker"}, "media_volume": volume});
    let mut r = rec(
        "ha_settings",
        &seed_id("ha_settings", "main"),
        T0 + n,
        W_A,
        n,
        data,
    );
    r.seq = None;
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[r]).unwrap();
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
        read_session_file(&self.dir).unwrap()
    }

    fn status(&self) -> HaStatus {
        self.app.state.ha_client.status()
    }

    fn connects(&self) -> usize {
        self.fake.ws().connects.len()
    }
}

/// One real second passes with the tokio clock where it is: for "nothing happens" checks, and to let the client read
/// what the fake has already sent before the clock moves on. A positive check waits for its event instead.
async fn settle() {
    real_wait(Duration::from_secs(1)).await;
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

/// The owner's media entities (2026-12-29): the Volume control, when it is another entity, is watched with the media
/// player in one subscription (the web's media bar shows its level); the same one, or none, adds nothing. The
/// Playback control is never watched here (the web shows nothing of it).
#[tokio::test(start_paused = true)]
async fn the_volume_control_is_watched_with_the_media_player() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    c.next_state().await;
    set_player_and_volume(&c.app, MP, json!({"entity_id": MP2, "name": "Amp"}), 2);
    c.fake
        .wait_until("the second subscription", |f| {
            f.ws().subscriptions.len() == 2
        })
        .await;
    assert_eq!(
        c.fake.ws().subscriptions[1],
        vec![MP.to_string(), MP2.to_string()]
    );
    // Both states go out, each its own; the snapshot holds both.
    let mut ids = vec![c.next_state().await.0, c.next_state().await.0];
    ids.sort();
    assert_eq!(ids, vec![MP.to_string(), MP2.to_string()]);
    assert_eq!(c.app.state.ha_client.current_states().len(), 2);
    // The volume control the same as the player: one entity again.
    set_player_and_volume(&c.app, MP, json!({"entity_id": MP, "name": "Speaker"}), 3);
    c.fake
        .wait_until("the third subscription", |f| {
            f.ws().subscriptions.len() == 3
        })
        .await;
    assert_eq!(c.fake.ws().subscriptions[2], vec![MP.to_string()]);
    // Null (an older record has none): the same, so nothing new.
    set_player_and_volume(&c.app, MP, Value::Null, 4);
    // A volume control id that is not one: only the player, the refusal logged without the value.
    set_player_and_volume(
        &c.app,
        MP,
        json!({"entity_id": "light.desk", "name": "Desk"}),
        5,
    );
    settle().await;
    assert_eq!(c.fake.ws().subscriptions.len(), 3);
    // A refused media player with a valid volume control: nothing is watched (no music controls without a player).
    let mut r = rec(
        "ha_settings",
        &seed_id("ha_settings", "main"),
        T0 + 6,
        W_A,
        6,
        json!({"media_player": {"entity_id": "all", "name": "All"},
            "media_volume": {"entity_id": MP2, "name": "Amp"}}),
    );
    r.seq = None;
    workoutd::slices::records::seams::apply_versions(&c.app.state.slices.records, &[r]).unwrap();
    c.fake
        .wait_until("the unsubscribe", |f| f.ws().unsubscribes.len() == 3)
        .await;
    settle().await;
    assert_eq!(c.fake.ws().subscriptions.len(), 3);
    assert!(c.app.state.ha_client.current_states().is_empty());
}

/// The owner's Volume level (2026-12-29) and the web's relative brightness: a volume level that is another entity is
/// watched with the player and its volume control, and the relative brightness light with them (or alone, without a
/// player); a light id that is not `light.*` is left out, logged without the value.
#[tokio::test(start_paused = true)]
async fn the_volume_level_and_the_light_are_watched() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    c.next_state().await;
    const LEVEL: &str = "media_player.receiver";
    const LIGHT: &str = "light.living_room";
    let write = |data: Value, n: i64| {
        let mut r = rec(
            "ha_settings",
            &seed_id("ha_settings", "main"),
            T0 + n,
            W_A,
            n,
            data,
        );
        r.seq = None;
        workoutd::slices::records::seams::apply_versions(&c.app.state.slices.records, &[r])
            .unwrap();
    };
    write(
        json!({"media_player": {"entity_id": MP, "name": "Speaker"},
            "media_volume": {"entity_id": MP2, "name": "Amp"},
            "media_volume_level": {"entity_id": LEVEL, "name": "Receiver"},
            "reference_light": {"entity_id": LIGHT, "name": "Living room"}}),
        2,
    );
    c.fake
        .wait_until("the second subscription", |f| {
            f.ws().subscriptions.len() == 2
        })
        .await;
    assert_eq!(
        c.fake.ws().subscriptions[1],
        vec![
            MP.to_string(),
            MP2.to_string(),
            LEVEL.to_string(),
            LIGHT.to_string()
        ]
    );
    // No player: the light alone.
    write(
        json!({"media_player": null, "reference_light": {"entity_id": LIGHT, "name": "Living room"}}),
        3,
    );
    c.fake
        .wait_until("the third subscription", |f| {
            f.ws().subscriptions.len() == 3
        })
        .await;
    assert_eq!(c.fake.ws().subscriptions[2], vec![LIGHT.to_string()]);
    // A light id of another domain: left out (the player alone).
    write(
        json!({"media_player": {"entity_id": MP, "name": "Speaker"},
            "reference_light": {"entity_id": "switch.hallway", "name": "Hallway"}}),
        4,
    );
    c.fake
        .wait_until("the fourth subscription", |f| {
            f.ws().subscriptions.len() == 4
        })
        .await;
    assert_eq!(c.fake.ws().subscriptions[3], vec![MP.to_string()]);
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
    let times = c.fake.refresh_times();
    assert_eq!(times[1] - times[0], Duration::from_secs(1));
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
    c.fake.wait_until("ping 1", |f| f.ws().pings == 1).await;
    c.fake
        .wait_until("ping 1 answered", |f| f.ws().pongs == 1)
        .await;
    // The pong is on the wire: the client reads it before the 10 s run out.
    settle().await;
    advance(Duration::from_secs(10)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    assert_eq!(c.status(), HaStatus::Connected);
    assert_eq!(c.fake.ws().pings, 1);

    c.fake.script(|s| s.answer_pings = false);
    advance(Duration::from_secs(20)).await;
    c.fake.wait_until("ping 2", |f| f.ws().pings == 2).await;
    settle().await;
    advance(Duration::from_secs(9)).await;
    settle().await;
    assert_eq!(c.status(), HaStatus::Connected);
    assert_eq!(c.connects(), 1);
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
    write_session_file(&dir, &session_at(&dead, FRESH)).unwrap();
    let mut app = TestApp::new();
    app.state = app.state.clone().with_ha(
        HaState::new(app.state.slices.db.clone(), Some(dir), None).allowing_loopback_for_tests(),
    );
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
    workoutd::slices::home_assistant::log::capture_start();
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

    let log = workoutd::slices::home_assistant::log::captured().join("\n");
    assert!(log.contains("connected"), "{log}");
    // R31: `docker compose logs workoutd | grep -i -E 'token|password'` prints nothing.
    let lower = log.to_lowercase();
    assert!(
        !lower.contains("token") && !lower.contains("password"),
        "a log line names a token or a password:\n{log}"
    );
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

#[tokio::test(start_paused = true)]
async fn a_revoked_web_login_falls_back_to_the_env_login() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::InvalidGrant]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        env: true,
        file_by_web: true,
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::LoggedOut).await;
    c.connected_and_subscribed(1).await;
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 1);
    let file = c.file().unwrap();
    assert_eq!(file.made_by, MadeBy::Env);
    assert_eq!(file.username, fake_ha::USERNAME);
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let status = c.app.call("GET", "/api/v1/ha", None, &cookie).await.json;
    assert_eq!(status["from_env"], true, "{status}");
    assert_eq!(status["username"], fake_ha::USERNAME, "{status}");
}

#[tokio::test(start_paused = true)]
async fn a_revoked_web_login_never_resends_an_env_login_the_settings_must_fix() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::InvalidGrant]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        env: true,
        file_by_web: true,
        env_error: Some("wrong_login"),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::LoggedOut).await;
    advance(Duration::from_secs(120)).await;
    settle().await;
    assert!(c.fake.calls_to("/auth/login_flow").is_empty());
    assert!(c.file().is_none());
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let status = c.app.call("GET", "/api/v1/ha", None, &cookie).await.json;
    assert_eq!(status["from_env"], true, "{status}");
    assert_eq!(status["env_error"], "wrong_login", "{status}");
}

#[tokio::test(start_paused = true)]
async fn a_media_player_id_that_is_not_one_is_never_subscribed_nor_logged() {
    workoutd::slices::home_assistant::log::capture_start();
    for bad in [
        "media_player.a\nplanted-newline-7c1",
        "media_player.a\"planted-quote-q2",
        "light.planted_domain_x9",
        "media_player.Planted_Upper",
        "media_player.",
        "media_player.a.planted_dot",
    ] {
        // The bad id is in the record when the socket opens, so the task reads it for sure.
        let mut c = start(Setup {
            player: Some(bad),
            ..Setup::default()
        })
        .await;
        c.wait_status(HaStatus::Connected).await;
        set_player(&c.app, Some(MP), false, 2);
        c.fake
            .wait_until("the subscription", |f| f.ws().subscriptions.len() == 1)
            .await;
        // Nothing was subscribed for the bad id: the first subscription is the good one's.
        assert_eq!(
            c.fake.ws().subscriptions,
            vec![vec![MP.to_string()]],
            "{bad:?}"
        );
        assert!(c.fake.ws().unsubscribes.is_empty(), "{bad:?}");
    }
    // An id over the cap.
    let long: &'static str =
        Box::leak(format!("media_player.{}", "a".repeat(300)).into_boxed_str());
    let mut c = start(Setup {
        player: Some(long),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Connected).await;
    set_player(&c.app, Some(MP), false, 2);
    c.fake
        .wait_until("the subscription", |f| f.ws().subscriptions.len() == 1)
        .await;
    assert_eq!(c.fake.ws().subscriptions, vec![vec![MP.to_string()]]);

    let log = workoutd::slices::home_assistant::log::captured().join("\n");
    assert!(log.contains("media player id refused"), "{log}");
    let lower = log.to_lowercase();
    assert!(
        !lower.contains("token") && !lower.contains("password"),
        "a log line names a token or a password:\n{log}"
    );
    assert!(!log.to_lowercase().contains("planted"), "{log}");
    assert!(!log.contains(&"a".repeat(300)));
}

#[tokio::test(start_paused = true)]
async fn a_session_replaced_during_a_refresh_drops_the_old_socket() {
    let mut c = start(Setup {
        file: None,
        ..Setup::default()
    })
    .await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let login =
        json!({"url": c.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = c
        .app
        .call("POST", "/api/v1/ha/login", Some(login.clone()), &cookie)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    c.connected_and_subscribed(1).await;

    // A REST 401 starts a refresh that will succeed; while its answer waits, a new login replaces the session.
    let gate = Arc::new(Notify::new());
    let g = gate.clone();
    c.fake.script(|s| s.refresh_gate = Some(g));
    c.fake.expire_access_tokens();
    let client = c.app.state.ha_client.clone();
    let fetch = tokio::spawn(async move { client.fetch_states().await });
    c.fake
        .wait_until("the refresh", |f| f.refresh_calls() == 1)
        .await;
    let r = c
        .app
        .call("POST", "/api/v1/ha/login", Some(login), &cookie)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let new_token = fake_ha::login_access_token(2);
    assert_eq!(c.file().unwrap().access_token.expose(), new_token);
    gate.notify_one();
    // Retried once with the new session (I1).
    assert_eq!(within("the fetch", fetch).await.unwrap(), Ok(vec![]));
    assert_eq!(c.fake.calls_to("/api/states").len(), 2);

    // The old socket is closed and the new session connects with its own token.
    c.fake
        .wait_until("the new connect", |f| f.ws().connects.len() == 2)
        .await;
    c.fake
        .wait_until("the old socket closed", |f| f.ws().closed >= 1)
        .await;
    c.wait_status(HaStatus::Connected).await;
    let ws = c.fake.ws();
    assert_eq!(ws.auths.last().unwrap(), &new_token);
    assert_eq!(c.connects(), 2);
    // The refreshed token of the old session was not written over the new one.
    assert_eq!(c.file().unwrap().access_token.expose(), new_token);
}

/// A connection through a web login (so a second login can replace it with other tokens).
async fn connected_by_web_login() -> (Conn, Auth, Value) {
    let mut c = start(Setup {
        file: None,
        ..Setup::default()
    })
    .await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let login =
        json!({"url": c.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = c
        .app
        .call("POST", "/api/v1/ha/login", Some(login.clone()), &cookie)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    c.connected_and_subscribed(1).await;
    (c, cookie, login)
}

/// A REST 401 starts a refresh whose answer (`answer`) is decided at once but held at the fake until the returned
/// gate is rung. Returns the fetch's join handle.
async fn fetch_with_a_held_refresh(
    c: &Conn,
    answer: RefreshAnswer,
) -> (
    Arc<Notify>,
    tokio::task::JoinHandle<
        Result<Vec<workoutd::slices::home_assistant::client::EntityStateJson>, HaCallError>,
    >,
) {
    let gate = Arc::new(Notify::new());
    let g = gate.clone();
    c.fake.script(|s| {
        s.refresh_gate = Some(g);
        s.refresh_answers = VecDeque::from([answer]);
    });
    c.fake.expire_access_tokens();
    let client = c.app.state.ha_client.clone();
    let fetch = tokio::spawn(async move { client.fetch_states().await });
    let before = c.fake.refresh_calls();
    c.fake
        .wait_until("the refresh", |f| f.refresh_calls() == before + 1)
        .await;
    (gate, fetch)
}

#[tokio::test(start_paused = true)]
async fn a_logout_during_a_refresh_drops_the_socket_and_writes_nothing() {
    let (mut c, cookie, _) = connected_by_web_login().await;
    let (gate, fetch) = fetch_with_a_held_refresh(&c, RefreshAnswer::Ok).await;
    let r = c
        .app
        .call("DELETE", "/api/v1/ha/session", None, &cookie)
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    gate.notify_one();
    assert_eq!(
        within("the fetch", fetch).await.unwrap(),
        Err(HaCallError::LoggedOut)
    );
    c.fake
        .wait_until("the socket closed", |f| f.ws().closed == 1)
        .await;
    c.wait_status(HaStatus::LoggedOut).await;
    // The refreshed token didn't bring the session back.
    assert!(c.file().is_none());
    advance(Duration::from_secs(60)).await;
    settle().await;
    assert_eq!(c.connects(), 1);
    assert_eq!(c.status(), HaStatus::LoggedOut);
}

#[tokio::test(start_paused = true)]
async fn a_refresh_revoked_after_a_new_login_keeps_the_new_session() {
    let (mut c, cookie, login) = connected_by_web_login().await;
    let (gate, fetch) = fetch_with_a_held_refresh(&c, RefreshAnswer::InvalidGrant).await;
    let r = c
        .app
        .call("POST", "/api/v1/ha/login", Some(login), &cookie)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    gate.notify_one();
    // Revoked, but the file is another login's now: it is kept and used (erase_revoked is false).
    assert_eq!(within("the fetch", fetch).await.unwrap(), Ok(vec![]));
    c.fake
        .wait_until("the new connect", |f| f.ws().connects.len() == 2)
        .await;
    c.wait_status(HaStatus::Connected).await;
    let file = c.file().expect("the new login's session is kept");
    assert_eq!(file.refresh_token.expose(), c.fake.refresh_tokens()[1]);
    assert_eq!(
        c.fake.ws().auths.last().unwrap(),
        &fake_ha::login_access_token(2)
    );
    assert!(c.fake.ws().closed >= 1);
}

#[tokio::test(start_paused = true)]
async fn a_call_never_waits_more_than_10_s() {
    // Queued behind a request that hangs: `Timeout` 10 s after it was asked, not when its own request gives up.
    let mut script = playing();
    script.states_hang = true;
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    let client = c.app.state.ha_client.clone();
    let first = tokio::spawn({
        let client = client.clone();
        async move { client.fetch_states().await }
    });
    c.fake
        .wait_until("the first request", |f| {
            f.calls_to("/api/states").len() == 1
        })
        .await;
    advance(Duration::from_secs(5)).await;
    let asked_at = tokio::time::Instant::now();
    let second = client.fetch_states();
    tokio::pin!(second);
    assert!(futures_util::poll!(&mut second).is_pending());
    advance(Duration::from_secs(5)).await;
    assert_eq!(
        within("the first", first).await.unwrap(),
        Err(HaCallError::Timeout)
    );
    c.fake
        .wait_until("the second request", |f| {
            f.calls_to("/api/states").len() == 2
        })
        .await;
    advance(Duration::from_secs(5)).await;
    assert_eq!(
        within("the second", second).await,
        Err(HaCallError::Timeout)
    );
    assert_eq!(asked_at.elapsed(), Duration::from_secs(10));

    // While the socket is still opening, a call answers at once.
    let gate = Arc::new(Notify::new());
    let mut script = playing();
    script.ws_gate = Some(gate.clone());
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.fake
        .wait_until("the socket", |f| f.ws().connects.len() == 1)
        .await;
    assert_eq!(c.status(), HaStatus::Connecting);
    let at = tokio::time::Instant::now();
    assert_eq!(
        c.app.state.ha_client.fetch_states().await,
        Err(HaCallError::Unreachable)
    );
    assert_eq!(at.elapsed(), Duration::ZERO);
    gate.notify_one();
    c.wait_status(HaStatus::Connected).await;
}

/// Makes a folder read-only until dropped (a panic included), so it stays removable.
struct ReadOnly(PathBuf);

impl ReadOnly {
    /// `None` when the folder stays writable anyway (root ignores the mode).
    fn new(dir: &std::path::Path) -> Option<ReadOnly> {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(dir, std::fs::Permissions::from_mode(0o500)).unwrap();
        let guard = ReadOnly(dir.to_path_buf());
        let probe = dir.join("probe");
        if std::fs::write(&probe, b"x").is_ok() {
            let _ = std::fs::remove_file(probe);
            return None;
        }
        Some(guard)
    }
}

impl Drop for ReadOnly {
    fn drop(&mut self) {
        use std::os::unix::fs::PermissionsExt;
        let _ = std::fs::set_permissions(&self.0, std::fs::Permissions::from_mode(0o700));
    }
}

#[tokio::test(start_paused = true)]
async fn a_logout_whose_erase_failed_shows_the_connection_again() {
    let mut c = start(Setup::default()).await;
    c.connected_and_subscribed(1).await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let Some(read_only) = ReadOnly::new(&c.dir) else {
        eprintln!("skipped: the folder stays writable (running as root)");
        return;
    };
    let r = c
        .app
        .call("DELETE", "/api/v1/ha/session", None, &cookie)
        .await;
    drop(read_only);
    assert_eq!(r.status, 500, "{}", r.text);
    // The file is still there: `connecting` at once, then the task finds the same session and shows its own status.
    c.wait_status(HaStatus::Connecting).await;
    c.wait_status(HaStatus::Connected).await;
    assert_eq!(c.connects(), 1);
}

#[tokio::test(start_paused = true)]
async fn replies_over_their_caps_are_refused() {
    // `/api/states` over 16 MiB: refused, not read whole.
    let mut script = playing();
    script.states = json!([{"entity_id": MP, "state": "on",
        "attributes": {"padding": "p".repeat(workoutd::slices::home_assistant::rest::MAX_STATES_BYTES)}}]);
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    match c.app.state.ha_client.fetch_states().await {
        Err(HaCallError::Refused {
            status: 200,
            reason,
        }) => assert_eq!(reason, "reply too large"),
        other => panic!("{other:?}"),
    }

    // A token reply over 64 KiB: not a refresh, the session kept, tried again after the backoff.
    let mut script = playing();
    script.refresh_answers = VecDeque::from([RefreshAnswer::Huge]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Unreachable).await;
    assert_eq!(
        c.file().unwrap().access_token.expose(),
        fake_ha::ACCESS_TOKEN
    );
    advance(Duration::from_secs(1)).await;
    c.wait_status(HaStatus::Connected).await;
}

#[tokio::test(start_paused = true)]
async fn a_tiny_expires_in_refreshes_30_s_apart() {
    let mut script = playing();
    script.refresh_expires_in = 10;
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    assert_eq!(c.fake.refresh_calls(), 1);
    advance(Duration::from_secs(29)).await;
    settle().await;
    assert_eq!(c.fake.refresh_calls(), 1);
    advance(Duration::from_secs(1)).await;
    c.fake
        .wait_until("the second refresh", |f| f.refresh_calls() == 2)
        .await;
    let times = c.fake.refresh_times();
    assert_eq!(times[1] - times[0], Duration::from_secs(30));
}

#[tokio::test(start_paused = true)]
async fn nothing_is_subscribed_for_a_session_that_ended_while_the_socket_opened() {
    let gate = Arc::new(Notify::new());
    let mut script = playing();
    script.ws_gate = Some(gate.clone());
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.fake
        .wait_until("the socket", |f| f.ws().connects.len() == 1)
        .await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let r = c
        .app
        .call("DELETE", "/api/v1/ha/session", None, &cookie)
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    gate.notify_one();
    c.fake
        .wait_until("the socket closed", |f| f.ws().closed == 1)
        .await;
    assert!(c.fake.ws().subscriptions.is_empty());
    assert_eq!(c.status(), HaStatus::LoggedOut);
    c.wait_status(HaStatus::LoggedOut).await;
}

#[tokio::test(start_paused = true)]
async fn a_call_whose_caller_gave_up_is_never_sent() {
    let mut script = playing();
    script.states_hang = true;
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    let client = c.app.state.ha_client.clone();
    // t = 0: a fetch that hangs holds the task until its own timeout at t = 10.
    let first = tokio::spawn({
        let client = client.clone();
        async move { client.fetch_states().await }
    });
    c.fake
        .wait_until("the first request", |f| {
            f.calls_to("/api/states").len() == 1
        })
        .await;
    // t = 1: a second fetch, served at t = 10, holds the task until t = 20.
    advance(Duration::from_secs(1)).await;
    let second = client.fetch_states();
    tokio::pin!(second);
    assert!(futures_util::poll!(&mut second).is_pending());
    // t = 5: a play/pause, still queued when its caller gives up at t = 15.
    advance(Duration::from_secs(4)).await;
    let play = client.call(ServiceCall {
        domain: "media_player".into(),
        service: "media_play_pause".into(),
        entity_id: MP.into(),
        data: json!({}),
    });
    tokio::pin!(play);
    assert!(futures_util::poll!(&mut play).is_pending());
    advance(Duration::from_secs(5)).await;
    assert_eq!(
        within("the first", first).await.unwrap(),
        Err(HaCallError::Timeout)
    );
    c.fake
        .wait_until("the second request", |f| {
            f.calls_to("/api/states").len() == 2
        })
        .await;
    advance(Duration::from_secs(5)).await;
    assert_eq!(within("the play", play).await, Err(HaCallError::Timeout));
    assert_eq!(
        within("the second", second).await,
        Err(HaCallError::Timeout)
    );
    // t = 20: the task is free; the play/pause comes up with nobody waiting for it.
    c.fake.script(|s| s.states_hang = false);
    advance(Duration::from_secs(5)).await;
    // A fetch after it is served after it, so by its answer the play/pause had its turn.
    assert_eq!(client.fetch_states().await, Ok(vec![]));
    assert!(
        c.fake
            .calls_to("/api/services/media_player/media_play_pause")
            .is_empty()
    );
}

/// 6e-3 review leftover: the retry after a 401 and its refresh is a second send, so it too is dropped when the caller
/// gave up while the refresh ran.
#[tokio::test(start_paused = true)]
async fn the_retry_after_a_401_is_not_sent_when_the_caller_gave_up() {
    let gate = Arc::new(Notify::new());
    let mut script = playing();
    script.refresh_gate = Some(gate.clone());
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    c.fake.expire_access_tokens();
    let client = c.app.state.ha_client.clone();
    let asked = tokio::spawn({
        let client = client.clone();
        async move {
            client
                .call(ServiceCall {
                    domain: "media_player".into(),
                    service: "media_play_pause".into(),
                    entity_id: MP.into(),
                    data: json!({}),
                })
                .await
        }
    });
    // The first try was answered 401; the refresh is held by the gate.
    c.fake
        .wait_until("the refresh", |f| f.refresh_calls() == 1)
        .await;
    asked.abort();
    assert!(within("the abort", asked).await.unwrap_err().is_cancelled());
    gate.notify_one();
    // A fetch after it is served after it, so by its answer the call had its turn.
    assert_eq!(within("the fetch", client.fetch_states()).await, Ok(vec![]));
    assert_eq!(
        c.fake
            .calls_to("/api/services/media_player/media_play_pause")
            .len(),
        1,
        "the first try only"
    );
}

#[tokio::test(start_paused = true)]
async fn fetch_services_reads_the_names_and_refreshes_on_a_401() {
    let mut script = playing();
    script.services = json!([
        {"domain": "notify", "services": {"notify": {}, "mobile_app_phone": {"name": "Send", "fields": {}}}},
        {"domain": "light", "services": {"turn_on": {"fields": {"brightness": {}}}}},
    ]);
    let mut c = start(Setup {
        script,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    c.fake.expire_access_tokens();
    let got = within("the services", c.app.state.ha_client.fetch_services())
        .await
        .unwrap();
    assert_eq!(
        got,
        vec![
            ServiceDomainJson {
                domain: "notify".into(),
                services: vec!["mobile_app_phone".into(), "notify".into()],
            },
            ServiceDomainJson {
                domain: "light".into(),
                services: vec!["turn_on".into()],
            },
        ]
    );
    assert_eq!(c.fake.refresh_calls(), 1);
    assert_eq!(c.fake.calls_to("/api/services").len(), 2);
}

/// R23: the task keeps the watched player's last state, so a web client that joins mid-way gets it at once. It is
/// forgotten when it no longer holds: the player changed, or the connection is gone.
#[tokio::test(start_paused = true)]
async fn the_current_state_is_kept_while_it_holds() {
    let mut c = start(Setup::default()).await;
    let client = c.app.state.ha_client.clone();
    let first = c.next_state().await;
    let state = |(id, state, attributes): (String, String, Value)| HaEvent::State {
        entity_id: id,
        state,
        attributes,
    };
    let first = state(first);
    assert_eq!(client.current_states(), vec![first.clone()]);
    assert_eq!(client.snapshot(), (HaStatus::Connected, vec![first]));

    c.fake.push_change(MP, json!({"+": {"s": "paused"}}));
    let paused = state(c.next_state().await);
    assert_eq!(client.current_states(), vec![paused]);

    // Another player: the old one's state is forgotten before the new subscription.
    set_player(&c.app, Some(MP2), false, 2);
    c.fake
        .wait_until("the unsubscribe", |f| f.ws().unsubscribes.len() == 1)
        .await;
    let second = state(c.next_state().await);
    assert!(matches!(&second, HaEvent::State { entity_id, .. } if entity_id == MP2));
    assert_eq!(client.current_states(), vec![second]);
    set_player(&c.app, None, false, 3);
    c.fake
        .wait_until("the unsubscribe", |f| f.ws().unsubscribes.len() == 2)
        .await;
    assert_eq!(client.current_states(), vec![]);

    // The connection drops: `unreachable` and no state.
    set_player(&c.app, Some(MP), false, 4);
    state(c.next_state().await);
    assert!(!client.current_states().is_empty());
    c.fake.drop_socket();
    c.wait_status(HaStatus::Unreachable).await;
    assert_eq!(client.snapshot(), (HaStatus::Unreachable, vec![]));
}

/// Task review M4: Home Assistant removing the watched player (`"r"`) forgets its state, so a page that joins later
/// isn't shown a removed player.
#[tokio::test(start_paused = true)]
async fn a_removed_player_has_no_current_state() {
    let mut c = start(Setup::default()).await;
    let client = c.app.state.ha_client.clone();
    c.next_state().await;
    assert!(!client.current_states().is_empty());
    c.fake.push_event(json!({"r": [MP]}));
    c.fake
        .wait_until("the removal sent", |f| f.ws().events == 1)
        .await;
    // Two round trips through the task: by the second, the socket message that came before the first has been read
    // (the task reads socket messages before commands).
    assert_eq!(within("fetch 1", client.fetch_states()).await, Ok(vec![]));
    assert_eq!(within("fetch 2", client.fetch_states()).await, Ok(vec![]));
    assert_eq!(client.snapshot(), (HaStatus::Connected, vec![]));
}

/// Ruling R26: only the watched player's state ever goes out. An event that names another entity emits nothing.
#[tokio::test(start_paused = true)]
async fn an_event_naming_another_entity_emits_nothing() {
    let mut c = start(Setup::default()).await;
    let client = c.app.state.ha_client.clone();
    c.next_state().await;
    c.fake.push_event(json!({"a": {"light.desk": {"s": "on"}},
        "c": {MP2: {"+": {"s": "paused"}}, "media_player.other": {"+": {"s": "on"}}}}));
    c.fake
        .wait_until("the event sent", |f| f.ws().events == 1)
        .await;
    // A real change of the player after it, on the same socket: the next state event is that one.
    c.fake.push_change(MP, json!({"+": {"s": "paused"}}));
    let (id, state, _) = c.next_state().await;
    assert_eq!((id.as_str(), state.as_str()), (MP, "paused"));
    assert!(
        matches!(client.current_states().as_slice(), [HaEvent::State { entity_id, .. }] if entity_id == MP)
    );
}

/// Status events still queued: the task's moves since the last `next_event`.
fn queued_statuses(c: &mut Conn) -> Vec<HaStatus> {
    let mut out = Vec::new();
    while let Ok(e) = c.events.try_recv() {
        if let HaEvent::Status(s) = e {
            out.push(s);
        }
    }
    out
}

#[tokio::test(start_paused = true)]
async fn a_session_at_a_name_resolving_to_loopback_never_connects_and_is_not_retried() {
    // FRESH goes straight to the socket; STALE refreshes first (the HTTP client's resolver refuses it).
    for expires in [FRESH, STALE] {
        let mut c = start(Setup {
            file: Some(expires),
            file_at_localhost: true,
            production_addresses: true,
            ..Setup::default()
        })
        .await;
        c.wait_status(HaStatus::Connecting).await;
        c.wait_status(HaStatus::Unreachable).await;
        advance(Duration::from_secs(120)).await;
        settle().await;
        assert_eq!(queued_statuses(&mut c), [], "{expires}");
        assert_eq!(c.status(), HaStatus::Unreachable);
        assert_eq!(c.connects(), 0);
        assert!(c.fake.calls().is_empty(), "{:?}", c.fake.calls());
        // The file is kept: a new login replaces it.
        assert!(c.file().is_some());
    }
}

#[tokio::test(start_paused = true)]
async fn a_session_file_at_a_literal_loopback_address_is_not_used() {
    let mut c = start(Setup {
        production_addresses: true,
        ..Setup::default()
    })
    .await;
    settle().await;
    advance(Duration::from_secs(120)).await;
    settle().await;
    assert!(!queued_statuses(&mut c).contains(&HaStatus::Connecting));
    assert_eq!(c.status(), HaStatus::LoggedOut);
    assert_eq!(c.connects(), 0);
    assert!(c.fake.calls().is_empty(), "{:?}", c.fake.calls());
}

#[tokio::test(start_paused = true)]
async fn a_session_at_a_name_connects_to_its_checked_address() {
    // With the test escape, `localhost` resolves to loopback and the socket goes to the address checked.
    let mut c = start(Setup {
        file_at_localhost: true,
        ..Setup::default()
    })
    .await;
    c.connected_and_subscribed(1).await;
    assert_eq!(c.connects(), 1);
}

/// TRY AGAIN, straight to `HaState::retry` (its web session alive).
async fn retry(c: &Conn) -> workoutd::slices::home_assistant::Retry {
    let clock: Arc<dyn workoutd::clock::Clock> = c.app.clock.clone();
    within("TRY AGAIN", c.app.state.slices.ha.retry(clock, || true)).await
}

#[tokio::test(start_paused = true)]
async fn try_again_ends_the_backoff_now_and_resets_it() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from([
        RefreshAnswer::Html403,
        RefreshAnswer::Html403,
        RefreshAnswer::Html403,
    ]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Unreachable).await;
    advance(Duration::from_secs(1)).await;
    c.fake
        .wait_until("the second try", |f| f.refresh_calls() == 2)
        .await;
    // Now waiting 2 s.
    settle().await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let r = c.app.call("POST", "/api/v1/ha/retry", None, &cookie).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"], "tried");
    // Tried at once (no time passed), and answered once that try failed.
    assert_eq!(c.fake.refresh_calls(), 3);
    assert_eq!(c.status(), HaStatus::Unreachable);
    // The backoff starts over: 1 s, not 4.
    advance(Duration::from_millis(999)).await;
    settle().await;
    assert_eq!(c.fake.refresh_calls(), 3);
    advance(Duration::from_millis(1)).await;
    c.wait_status(HaStatus::Connected).await;
    assert_eq!(c.fake.refresh_calls(), 4);

    // Connected: nothing to try.
    assert_eq!(
        retry(&c).await,
        workoutd::slices::home_assistant::Retry::Nothing
    );
    settle().await;
    assert_eq!(c.connects(), 1);
}

/// A connection task with no session and the env login refused once (`ha_refused`), on the frozen clock.
async fn env_refused() -> Conn {
    let mut script = playing();
    script.abort_reason = Some("something_new".into());
    let c = start(Setup {
        script,
        file: None,
        env: true,
        ..Setup::default()
    })
    .await;
    c.app
        .state
        .slices
        .ha
        .env_login_at_start(&*c.app.clock)
        .await;
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 1);
    c
}

#[tokio::test(start_paused = true)]
async fn a_second_try_again_within_5_s_waits_out_the_rest() {
    let c = env_refused().await;
    assert_eq!(
        retry(&c).await,
        workoutd::slices::home_assistant::Retry::Tried
    );
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 2);
    let tries = || c.fake.calls_to("/auth/login_flow").len();
    let (second, ()) = tokio::join!(retry(&c), async {
        settle().await;
        assert_eq!(tries(), 2);
        advance(Duration::from_millis(4999)).await;
        settle().await;
        assert_eq!(tries(), 2, "not before 5 s");
        advance(Duration::from_millis(1)).await;
    });
    assert_eq!(second, workoutd::slices::home_assistant::Retry::Tried);
    assert_eq!(tries(), 3);
}

#[tokio::test(start_paused = true)]
async fn a_web_session_that_ends_during_the_wait_tries_nothing() {
    let c = env_refused().await;
    let cookie = Auth::Cookie(c.app.account_cookie().await);
    let r = c.app.call("POST", "/api/v1/ha/retry", None, &cookie).await;
    assert_eq!(r.json["result"], "tried", "{}", r.text);
    let tries = || c.fake.calls_to("/auth/login_flow").len();
    assert_eq!(tries(), 2);
    let (second, ()) = tokio::join!(
        c.app.call("POST", "/api/v1/ha/retry", None, &cookie),
        async {
            settle().await;
            let out = c.app.call("POST", "/api/v1/logout", None, &cookie).await;
            assert_eq!(out.status, 204, "{}", out.text);
            advance(Duration::from_secs(5)).await;
        }
    );
    assert_eq!(second.status, 401, "{}", second.text);
    settle().await;
    assert_eq!(tries(), 2);
}

#[tokio::test(start_paused = true)]
async fn try_again_while_the_env_login_runs_starts_nothing_more() {
    let gate = Arc::new(Notify::new());
    let mut script = playing();
    script.token_gate = Some(gate.clone());
    let c = start(Setup {
        script,
        file: None,
        env: true,
        ..Setup::default()
    })
    .await;
    let (ha, clock) = (c.app.state.slices.ha.clone(), c.app.clock.clone());
    let env = tokio::spawn(async move { ha.env_login_at_start(&*clock).await });
    c.fake
        .wait_until("the token step", |f| !f.calls_to("/auth/token").is_empty())
        .await;
    let (asked, ()) = tokio::join!(retry(&c), async {
        settle().await;
        gate.notify_one();
    });
    assert_eq!(asked, workoutd::slices::home_assistant::Retry::Running);
    within("the env login", env).await.unwrap();
    assert_eq!(c.fake.calls_to("/auth/login_flow").len(), 1);
    assert!(c.file().is_some());
}

#[tokio::test(start_paused = true)]
async fn try_again_waits_for_its_own_attempt_not_one_that_ended_during_its_wait() {
    let mut script = playing();
    script.refresh_answers = VecDeque::from(vec![RefreshAnswer::Html403; 6]);
    let mut c = start(Setup {
        script,
        file: Some(STALE),
        ..Setup::default()
    })
    .await;
    c.wait_status(HaStatus::Unreachable).await;
    settle().await;
    // The first TRY AGAIN at T: one try, then the backoff from 1 s.
    assert_eq!(
        retry(&c).await,
        workoutd::slices::home_assistant::Retry::Tried
    );
    assert_eq!(c.fake.refresh_calls(), 2);
    let done = std::sync::atomic::AtomicBool::new(false);
    let gate = Arc::new(Notify::new());
    let (second, ()) = tokio::join!(
        async {
            let r = retry(&c).await;
            done.store(true, std::sync::atomic::Ordering::SeqCst);
            r
        },
        async {
            // While the second waits out its 5 s, the backoff's tries end (T+1, T+3).
            settle().await;
            advance(Duration::from_secs(1)).await;
            c.fake
                .wait_until("the try at T+1", |f| f.refresh_calls() == 3)
                .await;
            settle().await;
            advance(Duration::from_secs(2)).await;
            c.fake
                .wait_until("the try at T+3", |f| f.refresh_calls() == 4)
                .await;
            settle().await;
            let g = gate.clone();
            c.fake.script(|s| s.refresh_gate = Some(g));
            // T+5: its own try starts, held at the fake.
            advance(Duration::from_secs(2)).await;
            c.fake
                .wait_until("its own try", |f| f.refresh_calls() == 5)
                .await;
            settle().await;
            assert!(
                !done.load(std::sync::atomic::Ordering::SeqCst),
                "answered before its own try ended"
            );
            gate.notify_one();
        }
    );
    assert_eq!(second, workoutd::slices::home_assistant::Retry::Tried);
    assert!(done.load(std::sync::atomic::Ordering::SeqCst));
}
