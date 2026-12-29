//! The web Home Assistant login (plan 6e, Task 6e-2) against a fake Home Assistant on 127.0.0.1.

mod common;

use common::fake_ha::{self, FakeHa, Script};
use common::*;
use serde_json::{Value, json};
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};
use tokio::sync::Notify;
use workoutd::slices::home_assistant::seams::{read_session_file, write_session_file};
use workoutd::slices::home_assistant::secret::Secret;
use workoutd::slices::home_assistant::{HaEnvLogin, HaState, LOGIN_FLOW_MS, env_retry_delay};
use workoutd::slices::home_assistant::{HaSessionFile, MadeBy};

struct Ha {
    app: TestApp,
    dir: PathBuf,
    cookie: String,
    fake: FakeHa,
}

async fn setup(script: Script) -> Ha {
    setup_with(script, false).await
}

async fn setup_with(script: Script, env: bool) -> Ha {
    setup_full(script, env.then_some(None)).await
}

/// `env`: `Some(None)` sets the env login at the fake, `Some(Some(url))` at `url`.
async fn setup_full(script: Script, env: Option<Option<&str>>) -> Ha {
    setup_as(
        script,
        |fake| env.map(|url| url.map_or(fake.url.clone(), String::from)),
        true,
    )
    .await
}

/// `env_url`: the env login's URL, from the fake's. `loopback`: the test escape (false: loopback is refused as in
/// production).
async fn setup_as(
    script: Script,
    env_url: impl FnOnce(&FakeHa) -> Option<String>,
    loopback: bool,
) -> Ha {
    let fake = FakeHa::start(script).await;
    let dir = temp_dir();
    let env_login = env_url(&fake).map(|url| HaEnvLogin {
        url,
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    });
    let mut app = TestApp::new();
    let mut ha = HaState::new(app.state.slices.db.clone(), Some(dir.clone()), env_login);
    if loopback {
        ha = ha.allowing_loopback_for_tests();
    }
    app.state = app.state.clone().with_ha(ha);
    let cookie = app.account_cookie().await;
    Ha {
        app,
        dir,
        cookie,
        fake,
    }
}

impl Ha {
    fn auth(&self) -> Auth {
        Auth::Cookie(self.cookie.clone())
    }

    async fn login(&self, username: &str, password: &str) -> Resp {
        let body = json!({"url": self.fake.url, "username": username, "password": password});
        self.app
            .call("POST", "/api/v1/ha/login", Some(body), &self.auth())
            .await
    }

    async fn code(&self, code: &str) -> Resp {
        self.code_as(code, &self.auth()).await
    }

    async fn code_as(&self, code: &str, auth: &Auth) -> Resp {
        self.app
            .call(
                "POST",
                "/api/v1/ha/login/code",
                Some(json!({"code": code})),
                auth,
            )
            .await
    }

    async fn status(&self) -> Value {
        let r = self.app.call("GET", "/api/v1/ha", None, &self.auth()).await;
        assert_eq!(r.status, 200, "{}", r.text);
        r.json
    }

    async fn logout(&self) -> Resp {
        self.app
            .call("DELETE", "/api/v1/ha/session", None, &self.auth())
            .await
    }

    /// A second web session of the same account.
    async fn other_session(&self) -> Auth {
        let r = self
            .app
            .call(
                "POST",
                "/api/v1/login",
                Some(json!({"username": "owner", "password": "secret1"})),
                &Auth::None,
            )
            .await;
        assert_eq!(r.status, 200, "{}", r.text);
        Auth::Cookie(cookie_pair(&r.headers))
    }

    /// Ends the web session of `auth` (`POST /api/v1/logout`).
    async fn end_web_session(&self, auth: &Auth) {
        let r = self.app.call("POST", "/api/v1/logout", None, auth).await;
        assert_eq!(r.status, 204, "{}", r.text);
    }

    /// Once the login waits on the fake's `/auth/token`, ends the web session, then lets the token step answer.
    async fn end_web_session_during_the_token_step(&self, gate: &Notify) {
        self.fake
            .wait_until("the token step", |f| !f.calls_to("/auth/token").is_empty())
            .await;
        self.end_web_session(&self.auth()).await;
        gate.notify_one();
    }

    fn file(&self) -> Option<HaSessionFile> {
        read_session_file(&self.dir).unwrap()
    }

    /// TRY AGAIN.
    async fn retry(&self) -> Resp {
        self.app
            .call("POST", "/api/v1/ha/retry", None, &self.auth())
            .await
    }
}

fn assert_error(r: &Resp, status: u16, code: &str) {
    assert_eq!(r.status, status, "{}", r.text);
    assert_eq!(r.json["error"], code, "{}", r.text);
}

fn file_path(dir: &Path) -> PathBuf {
    dir.join("home-assistant.json")
}

#[tokio::test]
async fn login_without_two_factor_writes_the_file() {
    let ha = setup(Script::default()).await;
    let before = ha.status().await;
    assert_eq!(before["status"], "logged_out");
    assert_eq!(before["from_env"], false);
    assert_eq!(before["env_login"], false);
    assert_eq!(before["env_username"], Value::Null);
    assert_eq!(before["env_login_blocked"], false);
    assert_eq!(before["env_error"], Value::Null);

    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, json!({"result": "logged_in"}));

    let file = ha.file().expect("session file written");
    assert_eq!(file.url, ha.fake.url);
    assert_eq!(file.username, fake_ha::USERNAME);
    assert_eq!(file.access_token.expose(), fake_ha::ACCESS_TOKEN);
    assert_eq!(file.refresh_token.expose(), fake_ha::REFRESH_TOKEN);
    assert_eq!(file.expires_at_ms, T0 + fake_ha::EXPIRES_IN_S * 1000);

    let after = ha.status().await;
    assert_eq!(after["status"], "connecting");
    assert_eq!(after["url"], ha.fake.url);
    assert_eq!(after["username"], fake_ha::USERNAME);

    // The flow names this server and its redirect, as the device does with its own.
    let start = &ha.fake.calls_to("/auth/login_flow")[0].body;
    assert_eq!(start["client_id"], "http://sibyl-workoutd.local/");
    assert_eq!(start["handler"], json!(["homeassistant", null]));
    let token = &ha.fake.calls_to("/auth/token")[0].body;
    assert_eq!(token["client_id"], "http://sibyl-workoutd.local/");
    assert_eq!(token["grant_type"], "authorization_code");
}

#[tokio::test]
async fn two_factor_wrong_code_then_right_code() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, json!({"result": "two_factor"}));
    assert!(ha.file().is_none());

    let r = ha.code("000000").await;
    assert_error(&r, 401, "wrong_code");
    assert!(ha.file().is_none());

    let r = ha.code(fake_ha::CODE).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, json!({"result": "logged_in"}));
    assert!(ha.file().is_some());

    // The flow is used up.
    assert_error(&ha.code(fake_ha::CODE).await, 410, "login_expired");
}

#[tokio::test]
async fn invalid_auth_is_wrong_login() {
    let ha = setup(Script::default()).await;
    let r = ha.login(fake_ha::USERNAME, "not-the-password").await;
    assert_error(&r, 401, "wrong_login");
    assert!(ha.file().is_none());
    // A refused login does not hold the login slot.
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
}

#[tokio::test]
async fn refusals_map_to_their_codes() {
    for (form_error, abort, status, code) in [
        (Some("user_not_allowed"), None, 403, "user_not_allowed"),
        (None, Some("not_allowed"), 403, "user_not_allowed"),
        (None, Some("something_new"), 502, "ha_refused"),
        (Some("invalid_auth"), None, 401, "wrong_login"),
        (None, Some("login_expired"), 410, "login_expired"),
        (None, Some("invalid_flow"), 410, "login_expired"),
    ] {
        let ha = setup(Script {
            form_error: form_error.map(String::from),
            abort_reason: abort.map(String::from),
            ..Script::default()
        })
        .await;
        let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
        assert_error(&r, status, code);
        if code == "ha_refused" {
            assert!(
                r.json["detail"].as_str().unwrap().contains("something_new"),
                "{}",
                r.text
            );
        }
    }
}

#[tokio::test]
async fn an_oversized_login_flow_reply_is_ha_refused() {
    let ha = setup(Script {
        huge_flow_reply: true,
        ..Script::default()
    })
    .await;
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_error(&r, 502, "ha_refused");
    assert_eq!(r.json["detail"], "not a Home Assistant reply", "{}", r.text);
    // The credentials never followed the oversized first step.
    assert!(ha.fake.calls_to("/auth/login_flow/{id}").is_empty());
    assert!(ha.file().is_none());
}

#[tokio::test]
async fn a_flow_home_assistant_forgot_is_login_expired() {
    let ha = setup(Script {
        two_factor: true,
        forget_flows: true,
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    // The code step answers 404.
    assert_error(&ha.code(fake_ha::CODE).await, 410, "login_expired");
}

#[tokio::test]
async fn bad_url_is_422() {
    let ha = setup(Script::default()).await;
    for url in ["", "ftp://ha.lan", "http://user:pass@ha.lan:8123"] {
        let body = json!({"url": url, "username": "u", "password": "p"});
        let r = ha
            .app
            .call("POST", "/api/v1/ha/login", Some(body), &ha.auth())
            .await;
        assert_error(&r, 422, "bad_url");
    }
}

/// The fake as `localhost`: a name that resolves to loopback.
fn localhost_url(fake: &FakeHa) -> String {
    fake.url.replace("127.0.0.1", "localhost")
}

#[tokio::test]
async fn a_loopback_address_is_bad_url_and_never_reached() {
    let ha = setup_as(Script::default(), |_| None, false).await;
    for url in [localhost_url(&ha.fake), ha.fake.url.clone()] {
        let body =
            json!({"url": url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
        let r = ha
            .app
            .call("POST", "/api/v1/ha/login", Some(body), &ha.auth())
            .await;
        assert_error(&r, 422, "bad_url");
        assert!(
            r.json["detail"].as_str().unwrap().contains("isn't allowed")
                && r.json["detail"].as_str().unwrap().contains("unspecified"),
            "{}",
            r.text
        );
    }
    assert!(ha.fake.calls().is_empty(), "{:?}", ha.fake.calls());
    assert!(ha.file().is_none());
}

#[tokio::test]
async fn env_login_at_a_loopback_address_is_bad_url_and_not_retried() {
    for name in [false, true] {
        let ha = setup_as(
            Script::default(),
            |fake| {
                Some(if name {
                    localhost_url(fake)
                } else {
                    fake.url.clone()
                })
            },
            false,
        )
        .await;
        within(
            "the env login",
            ha.app.state.slices.ha.env_login_at_start(&*ha.app.clock),
        )
        .await;
        assert!(ha.file().is_none());
        let s = ha.status().await;
        assert_eq!(s["status"], "logged_out", "{s}");
        assert_eq!(s["env_error"], "bad_url", "{s}");
        assert!(ha.fake.calls().is_empty(), "{:?}", ha.fake.calls());
    }
}

#[tokio::test]
async fn a_code_after_5_min_is_login_expired() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.json, json!({"result": "two_factor"}));
    ha.app.clock.advance(LOGIN_FLOW_MS + 1);
    assert_error(&ha.code(fake_ha::CODE).await, 410, "login_expired");
    assert!(ha.file().is_none());
}

#[tokio::test]
async fn a_code_without_a_flow_or_from_another_session_is_login_expired() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    assert_error(&ha.code(fake_ha::CODE).await, 410, "login_expired");

    ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    let other = ha.other_session().await;
    assert_error(
        &ha.code_as(fake_ha::CODE, &other).await,
        410,
        "login_expired",
    );
    // The flow still belongs to the session that started it.
    assert_eq!(ha.code(fake_ha::CODE).await.status, 200);
}

#[tokio::test]
async fn a_login_from_another_session_while_one_waits_for_its_code_is_login_running() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    let other = ha.other_session().await;
    let body =
        json!({"url": ha.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = ha
        .app
        .call("POST", "/api/v1/ha/login", Some(body.clone()), &other)
        .await;
    assert_error(&r, 409, "login_running");

    // After 5 min the waiting one is replaced.
    ha.app.clock.advance(LOGIN_FLOW_MS + 1);
    let r = ha
        .app
        .call("POST", "/api/v1/ha/login", Some(body), &other)
        .await;
    assert_eq!(r.json, json!({"result": "two_factor"}), "{}", r.text);
    assert_eq!(ha.code_as(fake_ha::CODE, &other).await.status, 200);
}

#[tokio::test]
async fn a_second_login_from_the_same_session_replaces_its_own() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    // Back from the code step, the password typed again.
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.json, json!({"result": "two_factor"}), "{}", r.text);
    let r = ha.code(fake_ha::CODE).await;
    assert_eq!(r.status, 200, "{}", r.text);
    // The code went to the second flow.
    let steps = ha.fake.calls_to("/auth/login_flow/{id}");
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 2);
    assert!(steps.last().unwrap().body.get("code").is_some());
}

#[tokio::test]
async fn a_pending_login_of_an_ended_web_session_does_not_block() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    let other = ha.other_session().await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    ha.end_web_session(&ha.auth()).await;
    let body =
        json!({"url": ha.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    let r = ha
        .app
        .call("POST", "/api/v1/ha/login", Some(body), &other)
        .await;
    assert_eq!(r.json, json!({"result": "two_factor"}), "{}", r.text);
}

#[tokio::test]
async fn a_web_session_that_ends_during_the_login_saves_nothing() {
    let gate = Arc::new(Notify::new());
    let ha = setup(Script {
        token_gate: Some(gate.clone()),
        ..Script::default()
    })
    .await;
    let (r, ()) = tokio::join!(ha.login(fake_ha::USERNAME, fake_ha::PASSWORD), async {
        ha.end_web_session_during_the_token_step(&gate).await;
    });
    assert_error(&r, 401, "unauthorized");
    assert!(ha.file().is_none());
    // The fresh tokens are revoked: nothing keeps them.
    assert_eq!(ha.fake.revoked(), ha.fake.refresh_tokens());
}

#[tokio::test]
async fn a_web_session_that_ends_during_the_code_step_saves_nothing() {
    let gate = Arc::new(Notify::new());
    let ha = setup(Script {
        two_factor: true,
        token_gate: Some(gate.clone()),
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    let (r, ()) = tokio::join!(ha.code(fake_ha::CODE), async {
        ha.end_web_session_during_the_token_step(&gate).await;
    });
    assert_error(&r, 401, "unauthorized");
    assert!(ha.file().is_none());
    assert_eq!(ha.fake.revoked(), ha.fake.refresh_tokens());
}

#[tokio::test]
async fn a_code_while_home_assistant_is_away_may_be_sent_again() {
    let ha = setup(Script {
        two_factor: true,
        code_unavailable: 1,
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    assert_error(&ha.code(fake_ha::CODE).await, 503, "ha_unreachable");
    let r = ha.code(fake_ha::CODE).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert!(ha.file().is_some());
}

#[tokio::test]
async fn a_new_login_revokes_the_session_it_replaces() {
    let ha = setup(Script::default()).await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.status,
        200
    );
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.status,
        200
    );
    let issued = ha.fake.refresh_tokens();
    assert_eq!(issued.len(), 2);
    assert_eq!(ha.fake.revoked(), [issued[0].clone()]);
    assert_eq!(ha.file().unwrap().refresh_token.expose(), issued[1]);
}

#[tokio::test]
async fn unresolvable_host_is_ha_unreachable_within_10_s() {
    let ha = setup(Script::default()).await;
    let body = json!({"url": "http://nohost.invalid:8123", "username": "u", "password": "p"});
    let started = Instant::now();
    let r = ha
        .app
        .call("POST", "/api/v1/ha/login", Some(body), &ha.auth())
        .await;
    assert!(
        started.elapsed() < Duration::from_secs(12),
        "{:?}",
        started.elapsed()
    );
    assert_error(&r, 503, "ha_unreachable");
}

/// The owner checks the web session again under the store lock before it erases: a session that ended after the
/// request passed auth erases nothing and revokes nothing.
#[tokio::test]
async fn logout_after_the_web_session_ended_erases_nothing() {
    let ha = setup(Script::default()).await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.status,
        200
    );
    let token = ha.cookie.strip_prefix("sibyl_session=").unwrap();
    let who = workoutd::slices::accounts::seams::web_session(&ha.app.state.slices.accounts, token);
    ha.end_web_session(&ha.auth()).await;
    let r = ha
        .app
        .state
        .slices
        .ha
        .logout(&who, ha.app.clock.clone())
        .await;
    assert_eq!(
        r,
        Err(workoutd::slices::home_assistant::login::HaError::SessionEnded)
    );
    assert!(file_path(&ha.dir).exists());
    assert!(ha.fake.calls_to("/auth/revoke").is_empty());
}

#[tokio::test]
async fn logout_revokes_and_erases() {
    let ha = setup(Script::default()).await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.status,
        200
    );
    assert!(file_path(&ha.dir).exists());

    let r = ha.logout().await;
    assert_eq!(r.status, 204, "{}", r.text);
    let revokes = ha.fake.calls_to("/auth/revoke");
    assert_eq!(revokes.len(), 1);
    assert_eq!(revokes[0].body["token"], fake_ha::REFRESH_TOKEN);
    assert!(!file_path(&ha.dir).exists());
    assert_eq!(ha.status().await["status"], "logged_out");
}

#[tokio::test]
async fn logout_erases_even_when_the_revoke_fails() {
    let ha = setup(Script {
        revoke_fails: true,
        ..Script::default()
    })
    .await;
    ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(ha.logout().await.status, 204);
    assert!(!file_path(&ha.dir).exists());
}

#[cfg(unix)]
#[tokio::test]
async fn an_erase_that_fails_is_erase_failed() {
    use std::os::unix::fs::PermissionsExt;
    let ha = setup(Script::default()).await;
    ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    std::fs::set_permissions(&ha.dir, std::fs::Permissions::from_mode(0o500)).unwrap();
    let r = ha.logout().await;
    std::fs::set_permissions(&ha.dir, std::fs::Permissions::from_mode(0o700)).unwrap();
    assert_error(&r, 500, "erase_failed");
    // Logged out at Home Assistant all the same.
    assert_eq!(ha.fake.revoked(), [fake_ha::REFRESH_TOKEN]);
}

#[tokio::test]
async fn no_token_in_logs_or_errors() {
    workoutd::slices::home_assistant::log::capture_start();
    let mut bodies = Vec::new();

    let ha = setup(Script::default()).await;
    bodies.push(ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.text);
    bodies.push(ha.status().await.to_string());
    bodies.push(ha.login(fake_ha::USERNAME, "wrong-password").await.text);
    bodies.push(ha.logout().await.text);

    let two = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    bodies.push(two.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.text);
    bodies.push(two.code("000000").await.text);
    bodies.push(two.code(fake_ha::CODE).await.text);
    bodies.push(two.status().await.to_string());
    bodies.push(two.logout().await.text);
    // A code or a password sent as a number: the 422 doesn't quote it.
    let number: u64 = fake_ha::CODE.parse().unwrap();
    for (path, body) in [
        (
            "/api/v1/ha/login",
            json!({"url": two.fake.url, "username": fake_ha::USERNAME, "password": number}),
        ),
        ("/api/v1/ha/login/code", json!({"code": number})),
    ] {
        let r = two.app.call("POST", path, Some(body), &two.auth()).await;
        assert_error(&r, 422, "bad_json");
        bodies.push(r.text);
    }

    let refused = setup(Script {
        abort_reason: Some("something_new".into()),
        ..Script::default()
    })
    .await;
    bodies.push(
        refused
            .login(fake_ha::USERNAME, fake_ha::PASSWORD)
            .await
            .text,
    );

    let env = setup_with(
        Script {
            form_error: Some("invalid_auth".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    env.app
        .state
        .slices
        .ha
        .env_login_at_start(&*env.app.clock)
        .await;
    bodies.push(env.status().await.to_string());
    bodies.push(env.retry().await.text);
    bodies.push(env.status().await.to_string());

    let logs = workoutd::slices::home_assistant::log::captured();
    assert!(!logs.is_empty(), "the login logs something");
    // R31: `docker compose logs workoutd | grep -i -E 'token|password'` prints nothing.
    for line in &logs {
        let lower = line.to_lowercase();
        assert!(
            !lower.contains("token") && !lower.contains("password"),
            "a log line names a token or a password: {line}"
        );
    }
    let text = format!("{}\n{}", logs.join("\n"), bodies.join("\n"));
    for secret in [
        fake_ha::ACCESS_TOKEN,
        fake_ha::REFRESH_TOKEN,
        fake_ha::PASSWORD,
        fake_ha::AUTH_CODE,
        fake_ha::CODE,
    ] {
        assert!(!text.contains(secret), "{secret} leaked:\n{text}");
    }
}

#[tokio::test]
async fn a_device_token_is_refused() {
    let ha = setup(Script::default()).await;
    let token = ha.app.pair_with_cookie(&ha.cookie, "board").await;
    let auth = Auth::Bearer(token);
    let login =
        json!({"url": ha.fake.url, "username": fake_ha::USERNAME, "password": fake_ha::PASSWORD});
    for (method, path, body) in [
        ("GET", "/api/v1/ha", None),
        ("POST", "/api/v1/ha/login", Some(login)),
        ("POST", "/api/v1/ha/login/code", Some(json!({"code": "1"}))),
        ("DELETE", "/api/v1/ha/session", None),
        ("POST", "/api/v1/ha/retry", None),
    ] {
        let r = ha.app.call(method, path, body, &auth).await;
        assert_error(&r, 401, "unauthorized");
    }
    assert!(ha.fake.calls().is_empty());
}

#[tokio::test]
async fn env_login_writes_the_file_and_has_no_log_out() {
    let ha = setup_with(Script::default(), true).await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert_eq!(ha.file().unwrap().made_by, MadeBy::Env);
    let s = ha.status().await;
    assert_eq!(s["status"], "connecting");
    assert_eq!(s["from_env"], true);
    assert_eq!(s["env_login"], true);
    assert_eq!(s["env_error"], Value::Null);
    assert_eq!(s["username"], fake_ha::USERNAME);

    // Only a web login can be logged out of.
    assert_error(&ha.logout().await, 409, "env_login");
    assert!(ha.file().is_some());

    // A matching file is used as it is: no second login.
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 1);
}

const OTHER_USER: &str = "other-user";
const OTHER_PASSWORD: &str = "other-password-4c2a";

impl Ha {
    /// The fake takes `OTHER_USER` from now on (it knows one user at a time).
    fn other_user_at_home_assistant(&self) {
        self.fake.script(|s| {
            s.username = OTHER_USER.into();
            s.password = OTHER_PASSWORD.into();
        });
    }

    fn env_user_at_home_assistant(&self) {
        self.fake.script(|s| {
            s.username = fake_ha::USERNAME.into();
            s.password = fake_ha::PASSWORD.into();
        });
    }

    /// Waits until the env login's run has ended (it runs in the background after `run_env_login`).
    async fn env_run_ended(&self) {
        within("the env login's run", async {
            while self.app.state.slices.ha.env_login_running_for_tests() {
                fake_ha::real_wait(Duration::from_millis(10)).await;
            }
        })
        .await
    }

    /// Asks the status until `done` holds (the env login runs in the background after a LOG OUT).
    async fn status_until(&self, what: &str, done: impl Fn(&Value) -> bool) -> Value {
        within(what, async {
            loop {
                let s = self.status().await;
                if done(&s) {
                    return s;
                }
                fake_ha::real_wait(Duration::from_millis(20)).await;
            }
        })
        .await
    }
}

#[tokio::test]
async fn a_web_login_wins_over_the_env_login_also_after_a_restart() {
    let ha = setup_with(Script::default(), true).await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    ha.other_user_at_home_assistant();

    let r = ha.login(OTHER_USER, OTHER_PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, json!({"result": "logged_in"}));
    let file = ha.file().unwrap();
    assert_eq!(file.made_by, MadeBy::Web);
    assert_eq!(file.username, OTHER_USER);
    let s = ha.status().await;
    assert_eq!(s["from_env"], false, "{s}");
    assert_eq!(s["env_login"], true, "{s}");
    assert_eq!(s["env_username"], fake_ha::USERNAME, "{s}");
    assert_eq!(s["env_login_blocked"], false, "{s}");
    assert_eq!(s["username"], OTHER_USER, "{s}");
    assert_eq!(s["env_error"], Value::Null, "{s}");
    // The env login's tokens it replaced are revoked.
    assert_eq!(ha.fake.revoked(), [fake_ha::REFRESH_TOKEN]);

    // A restart: a new server over the same data folder, the env login still set.
    ha.env_user_at_home_assistant();
    let env = HaEnvLogin {
        url: ha.fake.url.clone(),
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    };
    let mut app = TestApp::new();
    let restarted = HaState::new(app.state.slices.db.clone(), Some(ha.dir.clone()), Some(env))
        .allowing_loopback_for_tests();
    app.state = app.state.clone().with_ha(restarted);
    app.state.slices.ha.env_login_at_start(&*app.clock).await;
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 2, "env, web");
    let file = ha.file().unwrap();
    assert_eq!(
        (file.made_by, file.username.as_str()),
        (MadeBy::Web, OTHER_USER)
    );
    let auth = Auth::Cookie(app.account_cookie().await);
    let s = app.call("GET", "/api/v1/ha", None, &auth).await.json;
    assert_eq!(s["from_env"], false, "{s}");
    assert_eq!(s["username"], OTHER_USER, "{s}");
}

#[tokio::test]
async fn log_out_of_a_web_login_goes_back_to_the_env_login() {
    let ha = setup_with(Script::default(), true).await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    ha.other_user_at_home_assistant();
    let r = ha.login(OTHER_USER, OTHER_PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let web_token = ha.file().unwrap().refresh_token.expose().to_string();
    ha.env_user_at_home_assistant();

    let r = ha.logout().await;
    assert_eq!(r.status, 204, "{}", r.text);
    let s = ha
        .status_until("the env login again", |s| s["status"] == "connecting")
        .await;
    assert_eq!(s["from_env"], true, "{s}");
    assert_eq!(s["username"], fake_ha::USERNAME, "{s}");
    let file = ha.file().unwrap();
    assert_eq!(
        (file.made_by, file.username.as_str()),
        (MadeBy::Env, fake_ha::USERNAME)
    );
    assert!(ha.fake.revoked().contains(&web_token));
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        3,
        "env, web, env"
    );
    // Back on the env login: no log out.
    assert_error(&ha.logout().await, 409, "env_login");
}

#[tokio::test]
async fn a_web_login_over_a_refused_env_login_and_back() {
    let ha = setup_with(
        Script {
            form_error: Some("invalid_auth".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    let s = ha.status().await;
    assert_eq!(
        (s["from_env"].clone(), s["env_error"].clone()),
        (json!(true), json!("wrong_login"))
    );

    // Another user that Home Assistant takes.
    ha.fake.script(|s| s.form_error = None);
    ha.other_user_at_home_assistant();
    let r = ha.login(OTHER_USER, OTHER_PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let s = ha.status().await;
    assert_eq!(s["from_env"], false, "{s}");
    assert_eq!(s["env_error"], Value::Null, "{s}");
    assert_eq!(s["username"], OTHER_USER, "{s}");
    // The refusal is hidden, but its LOG OUT won't log the env login in: said.
    assert_eq!(s["env_login_blocked"], true, "{s}");

    // LOG OUT: back to the env login, whose refusal stays. Its known-bad login is not sent again (IP ban).
    ha.env_user_at_home_assistant();
    assert_eq!(ha.logout().await.status, 204);
    // Decided within LOG OUT itself: no run was claimed.
    assert!(!ha.app.state.slices.ha.env_login_running_for_tests());
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        2,
        "env once, web once: nothing after LOG OUT"
    );
    let s = ha.status().await;
    assert_eq!(s["status"], "logged_out", "{s}");
    assert_eq!(s["from_env"], true, "{s}");
    assert_eq!(s["env_error"], "wrong_login", "{s}");
    assert_eq!(s["username"], fake_ha::USERNAME, "{s}");
    assert!(ha.file().is_none());
    // Nor by TRY AGAIN.
    assert_eq!(ha.retry().await.json["result"], "nothing");
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 2);
}

#[tokio::test]
async fn after_a_retryable_env_failure_log_out_runs_the_env_login_again() {
    let ha = setup_with(
        Script {
            abort_reason: Some("something_new".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert_eq!(ha.status().await["env_error"], "ha_refused");
    // Fixed on Home Assistant's side; a web login meanwhile.
    ha.fake.script(|s| s.abort_reason = None);
    ha.other_user_at_home_assistant();
    assert_eq!(ha.login(OTHER_USER, OTHER_PASSWORD).await.status, 200);
    assert_eq!(ha.status().await["env_login_blocked"], false);
    ha.env_user_at_home_assistant();
    assert_eq!(ha.logout().await.status, 204);
    let s = ha
        .status_until("the env login again", |s| s["status"] == "connecting")
        .await;
    assert_eq!(s["from_env"], true, "{s}");
    assert_eq!(s["env_error"], Value::Null, "{s}");
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        3,
        "env, web, env"
    );
    assert_eq!(ha.file().unwrap().made_by, MadeBy::Env);
}

#[tokio::test]
async fn a_file_from_before_made_by_for_the_env_user_is_the_env_logins() {
    let ha = setup_with(Script::default(), true).await;
    let json = format!(
        r#"{{"url":"{}","username":"{}","access_token":"old-access-7a","refresh_token":"old-refresh-8b","expires_at_ms":{}}}"#,
        ha.fake.url,
        fake_ha::USERNAME,
        T0 + 1_800_000
    );
    write_session_file(
        &ha.dir,
        &HaSessionFile {
            url: ha.fake.url.clone(),
            username: fake_ha::USERNAME.into(),
            access_token: Secret::from("x"),
            refresh_token: Secret::from("y"),
            expires_at_ms: T0,
            made_by: MadeBy::Env,
        },
    )
    .unwrap();
    std::fs::write(file_path(&ha.dir), json).unwrap();
    // Used as it is at start: no login.
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert!(ha.fake.calls_to("/auth/login_flow").is_empty());
    let s = ha.status().await;
    assert_eq!(s["from_env"], true, "{s}");
    assert_eq!(s["username"], fake_ha::USERNAME, "{s}");
    assert_error(&ha.logout().await, 409, "env_login");
    assert!(ha.file().is_some());
}

#[tokio::test]
async fn log_out_while_the_env_login_is_mid_try_lets_it_finish_and_runs_no_second_login() {
    let gate = Arc::new(Notify::new());
    let ha = setup_with(
        Script {
            token_gate: Some(gate.clone()),
            ..Script::default()
        },
        true,
    )
    .await;
    let (state, clock) = (ha.app.state.slices.ha.clone(), ha.app.clock.clone());
    let env = tokio::spawn(async move { state.env_login_at_start(&*clock).await });
    ha.fake
        .wait_until("the env login's token step", |f| {
            f.calls_to("/auth/token").len() == 1
        })
        .await;
    // A web login while it waits, then its LOG OUT: the env login is asked to run again (`again`).
    ha.fake.script(|s| s.token_gate = None);
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.status,
        200
    );
    assert_eq!(ha.logout().await.status, 204);
    gate.notify_one();
    within("the env login", env).await.unwrap();
    // Its tokens land on the empty file; the second run finds them and sends nothing.
    let file = ha.file().unwrap();
    assert_eq!(file.made_by, MadeBy::Env);
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        2,
        "env once, web once"
    );
    assert_eq!(ha.status().await["from_env"], true);
}

#[tokio::test]
async fn two_calls_to_go_back_to_the_env_login_close_together_start_one_run() {
    let ha = setup_with(Script::default(), true).await;
    let clock = ha.app.clock.clone();
    ha.app.state.slices.ha.run_env_login(clock.clone());
    // Claimed before the call returned, not once the spawned task first runs: the second call can't start another.
    assert!(ha.app.state.slices.ha.env_login_running_for_tests());
    ha.app.state.slices.ha.run_env_login(clock);
    ha.env_run_ended().await;
    assert_eq!(ha.status().await["from_env"], true);
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 1);
}

#[tokio::test]
async fn an_env_try_refused_while_log_out_asked_it_to_run_again_is_not_sent_again() {
    let gate = Arc::new(Notify::new());
    let ha = setup_with(
        Script {
            flow_gate: Some(gate.clone()),
            ..Script::default()
        },
        true,
    )
    .await;
    let (state, clock) = (ha.app.state.slices.ha.clone(), ha.app.clock.clone());
    let env = tokio::spawn(async move { state.env_login_at_start(&*clock).await });
    // The env login's credentials step waits; a web login goes through meanwhile, then its LOG OUT (`again`).
    ha.fake
        .wait_until("the env login's credentials step", |f| {
            f.flow_steps_gated() == 1
        })
        .await;
    ha.fake.script(|s| s.flow_gate = None);
    ha.other_user_at_home_assistant();
    assert_eq!(ha.login(OTHER_USER, OTHER_PASSWORD).await.status, 200);
    assert_eq!(ha.logout().await.status, 204);
    // Now Home Assistant refuses the env login's step.
    ha.env_user_at_home_assistant();
    ha.fake
        .script(|s| s.form_error = Some("invalid_auth".into()));
    gate.notify_one();
    within("the env login", env).await.unwrap();
    assert!(!ha.app.state.slices.ha.env_login_running_for_tests());
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        2,
        "env once, web once: the refused env login not sent again"
    );
    let s = ha.status().await;
    assert_eq!(s["env_error"], "wrong_login", "{s}");
    assert_eq!(s["env_login_blocked"], true, "{s}");
    assert!(ha.file().is_none());
}

#[tokio::test]
async fn a_web_login_file_at_an_address_no_longer_allowed_still_stops_the_env_login() {
    let ha = setup_with(Script::default(), true).await;
    let web = HaSessionFile {
        url: "http://169.254.10.20:8123".into(),
        username: OTHER_USER.into(),
        access_token: Secret::from("web-access-3e"),
        refresh_token: Secret::from("web-refresh-4f"),
        expires_at_ms: T0 + 1_800_000,
        made_by: MadeBy::Web,
    };
    write_session_file(&ha.dir, &web).unwrap();
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert!(ha.fake.calls_to("/auth/login_flow").is_empty());
    assert!(ha.fake.revoked().is_empty());
    assert_eq!(ha.file().unwrap(), web);
}

#[tokio::test]
async fn the_env_login_never_overwrites_a_web_login_made_meanwhile() {
    let gate = Arc::new(Notify::new());
    let ha = setup_with(
        Script {
            token_gate: Some(gate.clone()),
            ..Script::default()
        },
        true,
    )
    .await;
    let (state, clock) = (ha.app.state.slices.ha.clone(), ha.app.clock.clone());
    let env = tokio::spawn(async move { state.env_login_at_start(&*clock).await });
    // The env login waits on its token step; the web login goes through meanwhile.
    ha.fake
        .wait_until("the env login's token step", |f| {
            f.calls_to("/auth/token").len() == 1
        })
        .await;
    ha.fake.script(|s| s.token_gate = None);
    ha.other_user_at_home_assistant();
    let r = ha.login(OTHER_USER, OTHER_PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let web = ha.file().unwrap();
    assert_eq!(
        (web.made_by, web.username.as_str()),
        (MadeBy::Web, OTHER_USER)
    );

    // Now the env login's tokens come: not written, revoked.
    gate.notify_one();
    within("the env login", env).await.unwrap();
    assert_eq!(ha.file().unwrap(), web);
    let env_token = format!("{}-2", fake_ha::REFRESH_TOKEN);
    assert_eq!(ha.fake.revoked(), [env_token]);
    let s = ha.status().await;
    assert_eq!(s["from_env"], false, "{s}");
    assert_eq!(s["env_error"], Value::Null, "{s}");
}

#[tokio::test]
async fn a_web_login_ends_the_env_logins_backoff() {
    let ha = setup_with(
        Script {
            unavailable: 1,
            ..Script::default()
        },
        true,
    )
    .await;
    let (state, clock) = (ha.app.state.slices.ha.clone(), ha.app.clock.clone());
    let env = tokio::spawn(async move { state.env_login_at_start(&*clock).await });
    ha.fake
        .wait_until("the env login's first try", |f| {
            f.calls_to("/auth/login_flow").len() == 1
        })
        .await;
    // Past its answer: the 1 s wait has begun.
    tokio::time::sleep(Duration::from_millis(100)).await;
    let asked = Instant::now();
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.status, 200, "{}", r.text);
    within("the env login", env).await.unwrap();
    assert!(
        asked.elapsed() < Duration::from_millis(800),
        "stopped before its wait ended"
    );
    assert_eq!(
        ha.fake.calls_to("/auth/login_flow").len(),
        2,
        "env once, web once"
    );
    assert_eq!(ha.file().unwrap().made_by, MadeBy::Web);
    assert_eq!(ha.status().await["from_env"], false);
}

#[tokio::test]
async fn env_login_erases_another_users_session_first() {
    let ha = setup_with(
        Script {
            form_error: Some("invalid_auth".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    let old = HaSessionFile {
        url: ha.fake.url.clone(),
        username: "other-user".into(),
        access_token: Secret::from("old-access-token-1c"),
        refresh_token: Secret::from("old-refresh-token-2d"),
        expires_at_ms: T0,
        made_by: MadeBy::Env,
    };
    write_session_file(&ha.dir, &old).unwrap();
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    // Refused: logged out, not left as another user's session.
    assert!(ha.file().is_none());
    let s = ha.status().await;
    assert_eq!(s["status"], "logged_out");
    assert_eq!(s["username"], fake_ha::USERNAME);
    assert_eq!(s["env_error"], "wrong_login");
    assert_eq!(ha.fake.revoked(), ["old-refresh-token-2d"]);
}

#[tokio::test]
async fn env_url_that_does_not_normalise_is_null_with_bad_url() {
    let ha = setup_full(
        Script::default(),
        Some(Some("http://user:pw-in-env-9e@ha.lan:8123")),
    )
    .await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    let r = ha.app.call("GET", "/api/v1/ha", None, &ha.auth()).await;
    assert_eq!(r.json["url"], Value::Null, "{}", r.text);
    assert_eq!(r.json["env_error"], "bad_url", "{}", r.text);
    assert!(!r.text.contains("pw-in-env-9e"), "{}", r.text);
    assert!(ha.fake.calls().is_empty());
}

#[tokio::test]
async fn env_login_refusals_are_reported_and_not_retried() {
    for (script, code) in [
        (
            Script {
                form_error: Some("invalid_auth".into()),
                ..Script::default()
            },
            "wrong_login",
        ),
        (
            Script {
                two_factor: true,
                ..Script::default()
            },
            "two_factor",
        ),
        (
            Script {
                abort_reason: Some("user_not_allowed".into()),
                ..Script::default()
            },
            "user_not_allowed",
        ),
    ] {
        let ha = setup_with(script, true).await;
        ha.app
            .state
            .slices
            .ha
            .env_login_at_start(&*ha.app.clock)
            .await;
        assert!(ha.file().is_none());
        let s = ha.status().await;
        assert_eq!(s["status"], "logged_out");
        assert_eq!(s["from_env"], true);
        assert_eq!(s["env_error"], code);
        assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 1, "{code}");
    }
}

#[tokio::test]
async fn env_login_retries_while_home_assistant_is_unreachable() {
    let ha = setup_with(
        Script {
            unavailable: 1,
            ..Script::default()
        },
        true,
    )
    .await;
    let started = Instant::now();
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert!(started.elapsed() >= Duration::from_millis(900));
    assert!(ha.file().is_some());
    assert_eq!(ha.status().await["env_error"], Value::Null);
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 2);
}

#[test]
fn env_retry_backs_off_to_30_s() {
    let delays: Vec<u64> = (0..8).map(|n| env_retry_delay(n).as_secs()).collect();
    assert_eq!(delays, [1, 2, 4, 8, 16, 30, 30, 30]);
}

#[tokio::test]
async fn try_again_cuts_the_env_logins_backoff_short() {
    let ha = setup_with(
        Script {
            unavailable: 100,
            ..Script::default()
        },
        true,
    )
    .await;
    let state = ha.app.state.slices.ha.clone();
    let clock = ha.app.clock.clone();
    let env = tokio::spawn(async move { state.env_login_at_start(&*clock).await });
    // Two tries: 1 s apart, then a wait of 2 s.
    ha.fake
        .wait_until("two tries", |f| f.calls_to("/auth/login_flow").len() == 2)
        .await;
    // Past the second answer: the wait has begun (a TRY AGAIN during a try is `running`).
    tokio::time::sleep(Duration::from_millis(300)).await;
    assert_eq!(ha.status().await["env_error"], "ha_unreachable");
    ha.fake.script(|s| s.unavailable = 0);
    let asked = Instant::now();
    let r = ha.retry().await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"], "tried");
    // Answered once the try ended: logged in, well before the 2 s.
    assert!(asked.elapsed() < Duration::from_millis(1500));
    assert!(ha.file().is_some());
    assert_eq!(ha.status().await["env_error"], Value::Null);
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 3);
    within("the env login", env).await.unwrap();
}

#[tokio::test]
async fn try_again_runs_a_refused_env_login_again() {
    let ha = setup_with(
        Script {
            abort_reason: Some("something_new".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    assert_eq!(ha.status().await["env_error"], "ha_refused");
    // Fixed on Home Assistant's side meanwhile.
    ha.fake.script(|s| s.abort_reason = None);
    let r = ha.retry().await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"], "tried");
    assert!(ha.file().is_some());
    let s = ha.status().await;
    assert_eq!(s["env_error"], Value::Null);
    assert_eq!(s["status"], "connecting");
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 2);
}

#[tokio::test]
async fn try_again_with_nothing_to_try_sends_nothing() {
    // Logged out, no env login: only a login helps.
    let ha = setup(Script::default()).await;
    let r = ha.retry().await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"], "nothing");
    assert!(ha.fake.calls().is_empty());
}

#[tokio::test]
async fn try_again_needs_a_web_session() {
    let ha = setup_with(
        Script {
            form_error: Some("invalid_auth".into()),
            ..Script::default()
        },
        true,
    )
    .await;
    ha.app
        .state
        .slices
        .ha
        .env_login_at_start(&*ha.app.clock)
        .await;
    let r = ha
        .app
        .call("POST", "/api/v1/ha/retry", None, &Auth::None)
        .await;
    assert_error(&r, 401, "unauthorized");
    ha.end_web_session(&ha.auth()).await;
    assert_error(&ha.retry().await, 401, "unauthorized");
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 1);
}

#[tokio::test]
async fn try_again_never_sends_a_login_the_servers_settings_must_fix() {
    let refusals = [
        (
            Script {
                form_error: Some("invalid_auth".into()),
                ..Script::default()
            },
            None,
            "wrong_login",
        ),
        (
            Script {
                two_factor: true,
                ..Script::default()
            },
            None,
            "two_factor",
        ),
        (
            Script {
                abort_reason: Some("user_not_allowed".into()),
                ..Script::default()
            },
            None,
            "user_not_allowed",
        ),
        (
            Script::default(),
            Some("http://user:pw-in-env-9e@ha.lan:8123"),
            "bad_url",
        ),
    ];
    for (script, url, code) in refusals {
        let ha = setup_full(script, Some(url)).await;
        ha.app
            .state
            .slices
            .ha
            .env_login_at_start(&*ha.app.clock)
            .await;
        assert_eq!(ha.status().await["env_error"], code);
        let before = ha.fake.calls().len();
        let r = ha.retry().await;
        assert_eq!(r.status, 200, "{}", r.text);
        assert_eq!(r.json["result"], "nothing", "{code}");
        assert_eq!(ha.fake.calls().len(), before, "{code}: nothing sent");
        assert_eq!(ha.status().await["env_error"], code);
    }
}

#[tokio::test]
async fn try_again_never_sends_a_login_for_an_untrusted_certificate() {
    // The fake speaks plain HTTP, so the env login's `tls_untrusted` is set directly.
    let fake = FakeHa::start(Script::default()).await;
    let env = HaEnvLogin {
        url: fake.url.clone(),
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    };
    let mut app = TestApp::new();
    let ha = HaState::new(app.state.slices.db.clone(), Some(temp_dir()), Some(env))
        .allowing_loopback_for_tests()
        .with_env_error_for_tests("tls_untrusted");
    app.state = app.state.clone().with_ha(ha);
    let auth = Auth::Cookie(app.account_cookie().await);
    let r = app.call("POST", "/api/v1/ha/retry", None, &auth).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"], "nothing");
    assert!(fake.calls().is_empty());
    let s = app.call("GET", "/api/v1/ha", None, &auth).await;
    assert_eq!(s.json["env_error"], "tls_untrusted", "{}", s.text);
}
