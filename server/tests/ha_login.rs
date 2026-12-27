//! The web Home Assistant login (plan 6e, Task 6e-2) against a fake Home Assistant on 127.0.0.1.

mod common;

use common::fake_ha::{self, FakeHa, Script};
use common::*;
use serde_json::{Value, json};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};
use workoutd::ha::secret::Secret;
use workoutd::ha::session_file::{self, HaSessionFile};
use workoutd::ha::{HaEnvLogin, HaState, env_retry_delay};

const LOGIN_FLOW_MS: i64 = 5 * 60 * 1000;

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
    let fake = FakeHa::start(script).await;
    let dir = temp_dir();
    let env_login = env.then(|| HaEnvLogin {
        url: fake.url.clone(),
        username: fake_ha::USERNAME.into(),
        password: Secret::from(fake_ha::PASSWORD),
    });
    let mut app = TestApp::new();
    app.state = app
        .state
        .clone()
        .with_ha(HaState::new(Some(dir.clone()), env_login));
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

    fn file(&self) -> Option<HaSessionFile> {
        session_file::read(&self.dir).unwrap()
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
    let r = ha
        .app
        .call(
            "POST",
            "/api/v1/login",
            Some(json!({"username": "owner", "password": "secret1"})),
            &Auth::None,
        )
        .await;
    let other = Auth::Cookie(cookie_pair(&r.headers));
    assert_error(
        &ha.code_as(fake_ha::CODE, &other).await,
        410,
        "login_expired",
    );
    // The flow still belongs to the session that started it.
    assert_eq!(ha.code(fake_ha::CODE).await.status, 200);
}

#[tokio::test]
async fn a_second_login_while_one_waits_for_its_code_is_login_running() {
    let ha = setup(Script {
        two_factor: true,
        ..Script::default()
    })
    .await;
    assert_eq!(
        ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await.json,
        json!({"result": "two_factor"})
    );
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_error(&r, 409, "login_running");

    // After 5 min the waiting one is replaced.
    ha.app.clock.advance(LOGIN_FLOW_MS + 1);
    let r = ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await;
    assert_eq!(r.json, json!({"result": "two_factor"}), "{}", r.text);
    assert_eq!(ha.code(fake_ha::CODE).await.status, 200);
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
}

#[tokio::test]
async fn no_token_in_logs_or_errors() {
    workoutd::ha::log::capture_start();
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
    env.app.state.ha.env_login_at_start(&*env.app.clock).await;
    bodies.push(env.status().await.to_string());

    let logs = workoutd::ha::log::captured();
    assert!(!logs.is_empty(), "the login logs something");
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
    ] {
        let r = ha.app.call(method, path, body, &auth).await;
        assert_error(&r, 401, "unauthorized");
    }
    assert!(ha.fake.calls().is_empty());
}

#[tokio::test]
async fn env_login_writes_the_file_and_blocks_the_web_login() {
    let ha = setup_with(Script::default(), true).await;
    ha.app.state.ha.env_login_at_start(&*ha.app.clock).await;
    assert!(ha.file().is_some());
    let s = ha.status().await;
    assert_eq!(s["status"], "connecting");
    assert_eq!(s["from_env"], true);
    assert_eq!(s["env_error"], Value::Null);
    assert_eq!(s["username"], fake_ha::USERNAME);

    assert_error(
        &ha.login(fake_ha::USERNAME, fake_ha::PASSWORD).await,
        409,
        "env_login",
    );
    assert_error(&ha.logout().await, 409, "env_login");
    assert!(ha.file().is_some());

    // A matching file is used as it is: no second login.
    ha.app.state.ha.env_login_at_start(&*ha.app.clock).await;
    assert_eq!(ha.fake.calls_to("/auth/login_flow").len(), 1);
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
        ha.app.state.ha.env_login_at_start(&*ha.app.clock).await;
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
    ha.app.state.ha.env_login_at_start(&*ha.app.clock).await;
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
