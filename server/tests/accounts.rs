mod common;
use common::{Auth, TestApp, cookie_pair};
use serde_json::json;
use workoutd::auth::SESSION_MS;

fn creds(u: &str, p: &str) -> Option<serde_json::Value> {
    Some(json!({"username": u, "password": p}))
}

#[tokio::test]
async fn first_visit_sets_up_the_first_account() {
    let app = TestApp::new();
    let r = app.call("GET", "/api/v1/setup", None, &Auth::None).await;
    assert_eq!(r.json, json!({"needs_setup": true}));
    let r = app
        .call(
            "POST",
            "/api/v1/setup",
            Some(json!({"username": "Owner", "password": "secret1", "setup_token": app.setup_token()})),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 201);
    assert_eq!(r.json, json!({"username": "owner"}));
    let c = r.headers["set-cookie"].to_str().unwrap().to_string();
    for part in [
        "sibyl_session=",
        "HttpOnly",
        "SameSite=Lax",
        "Path=/",
        "Max-Age=2592000",
    ] {
        assert!(c.contains(part), "{c}");
    }
    assert!(!c.contains("Secure"), "{c}");
    let r = app
        .call(
            "GET",
            "/api/v1/me",
            None,
            &Auth::Cookie(cookie_pair(&r.headers)),
        )
        .await;
    assert_eq!(r.json, json!({"username": "owner"}));
    let r = app.call("GET", "/api/v1/setup", None, &Auth::None).await;
    assert_eq!(r.json, json!({"needs_setup": false}));
    let r = app
        .call("POST", "/api/v1/setup", creds("x", "secret1"), &Auth::None)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (409, Some("already_set_up"))
    );
}

#[tokio::test]
async fn wrong_password_then_rate_limit() {
    let app = TestApp::new();
    app.account_cookie().await;
    for _ in 0..5 {
        let r = app
            .call(
                "POST",
                "/api/v1/login",
                creds("owner", "wrong1"),
                &Auth::None,
            )
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (401, Some("bad_login"))
        );
    }
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (429, Some("rate_limited"))
    );
    app.clock.advance(900_001);
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 200);
    assert!(
        r.headers["set-cookie"]
            .to_str()
            .unwrap()
            .contains("sibyl_session=")
    );
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("nobody", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (401, Some("bad_login"))
    );
}

#[tokio::test]
async fn logout_and_expiry_end_the_session() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = app
        .call(
            "POST",
            "/api/v1/logout",
            None,
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 204);
    assert!(
        r.headers["set-cookie"]
            .to_str()
            .unwrap()
            .contains("Max-Age=0")
    );
    let r = app
        .call("GET", "/api/v1/me", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 401);
    let r = app.call("POST", "/api/v1/logout", None, &Auth::None).await;
    assert_eq!(r.status, 204);
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    let cookie = cookie_pair(&r.headers);
    let r = app
        .call("GET", "/api/v1/me", None, &Auth::Cookie(cookie.clone()))
        .await;
    assert_eq!(r.status, 200);
    app.clock.advance(SESSION_MS + 1);
    let r = app
        .call("GET", "/api/v1/me", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 401);
}

#[tokio::test]
async fn accounts_need_a_login_and_unique_names() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            creds("guest", "secret2"),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 401);
    let auth = Auth::Cookie(cookie);
    let r = app
        .call("POST", "/api/v1/accounts", creds("guest", "secret2"), &auth)
        .await;
    assert_eq!((r.status, r.json), (201, json!({"username": "guest"})));
    let r = app
        .call("POST", "/api/v1/accounts", creds("GUEST", "secret2"), &auth)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (409, Some("username_taken"))
    );
    let r = app.call("GET", "/api/v1/accounts", None, &auth).await;
    assert_eq!(r.json, json!({"accounts": ["guest", "owner"]}));
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("guest", "secret2"),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 200);
}

#[tokio::test]
async fn credentials_rules() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let long_pw = "p".repeat(129);
    let long_name = "n".repeat(33);
    for (u, p, code) in [
        ("fine", "12345", "bad_password"),
        ("fine", long_pw.as_str(), "bad_password"),
        ("a b", "secret1", "bad_username"),
        ("", "secret1", "bad_username"),
        (long_name.as_str(), "secret1", "bad_username"),
    ] {
        let r = app
            .call("POST", "/api/v1/accounts", creds(u, p), &auth)
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (422, Some(code)),
            "{u:?}"
        );
    }
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            creds(&"n".repeat(32), &"p".repeat(128)),
            &auth,
        )
        .await;
    assert_eq!(r.status, 201);
}

#[tokio::test]
async fn passwords_are_argon2id() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let r = app
        .call("POST", "/api/v1/accounts", creds("guest", "secret1"), &auth)
        .await;
    assert_eq!(r.status, 201);
    let hashes: Vec<String> = {
        let conn = app.state.store.lock();
        let mut st = conn
            .prepare("SELECT password_hash FROM accounts ORDER BY id")
            .unwrap();
        st.query_map([], |r| r.get(0))
            .unwrap()
            .map(|x| x.unwrap())
            .collect()
    };
    assert_eq!(hashes.len(), 2);
    for h in &hashes {
        assert!(h.starts_with("$argon2id$v=19$m=19456,t=2,p=1$"), "{h}");
        assert!(!h.contains("secret1"));
    }
    assert_ne!(hashes[0], hashes[1]);
}

#[tokio::test]
async fn login_demands_json() {
    let app = TestApp::new();
    let r = app
        .call_raw(
            "POST",
            "/api/v1/login",
            "text/plain",
            b"x".to_vec(),
            &Auth::None,
        )
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (415, Some("not_json"))
    );
    let r = app
        .call_raw(
            "POST",
            "/api/v1/login",
            "application/json",
            b"{".to_vec(),
            &Auth::None,
        )
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (400, Some("bad_json"))
    );
}

#[tokio::test]
async fn a_device_token_is_not_a_web_login() {
    let app = TestApp::new();
    let token = workoutd::ids::random_hex(32);
    app.state
        .store
        .lock()
        .execute(
            "INSERT INTO devices (name, token_hash, created_at_ms) VALUES ('d', ?1, 0)",
            [workoutd::ids::sha256_hex(&token)],
        )
        .unwrap();
    let r = app
        .call("GET", "/api/v1/me", None, &Auth::Bearer(token))
        .await;
    assert_eq!(r.status, 401);
}

use std::sync::Arc;
use workoutd::auth::LoginLimiter;

#[tokio::test]
async fn setup_needs_the_setup_token() {
    let app = TestApp::new();
    let good = app.setup_token();
    assert!(
        good.len() >= 32 && good.bytes().all(|b| b.is_ascii_hexdigit()),
        "{}",
        good.len()
    );
    for body in [
        json!({"username": "owner", "password": "secret1"}),
        json!({"username": "owner", "password": "secret1", "setup_token": "wrong"}),
        json!({"username": "owner", "password": "secret1", "setup_token": good.to_uppercase()}),
    ] {
        let r = app
            .call("POST", "/api/v1/setup", Some(body), &Auth::None)
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (401, Some("bad_setup_token")),
            "{}",
            r.text
        );
        assert!(!r.text.contains(&good));
    }
    let r = app.call("GET", "/api/v1/setup", None, &Auth::None).await;
    assert_eq!(r.json, json!({"needs_setup": true}));
    let r = app
        .call(
            "POST",
            "/api/v1/setup",
            Some(json!({"username": "owner", "password": "secret1", "setup_token": good})),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 201);
    // the token is void once an account exists
    let r = app
        .call(
            "POST",
            "/api/v1/setup",
            Some(json!({"username": "x", "password": "secret1", "setup_token": good})),
            &Auth::None,
        )
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (409, Some("already_set_up"))
    );
    assert!(app.state.setup_token.lock().unwrap().is_none());
}

#[tokio::test]
async fn setup_checks_existence_before_the_body() {
    let app = TestApp::new();
    app.account_cookie().await;
    let r = app
        .call("POST", "/api/v1/setup", creds("a b", "1"), &Auth::None)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (409, Some("already_set_up"))
    );
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn concurrent_wrong_guesses_get_five_tries() {
    let app = Arc::new(TestApp::new());
    app.account_cookie().await;
    let mut tasks = Vec::new();
    for _ in 0..10 {
        let app = app.clone();
        tasks.push(tokio::spawn(async move {
            app.call(
                "POST",
                "/api/v1/login",
                creds("owner", "wrong1"),
                &Auth::None,
            )
            .await
            .status
        }));
    }
    let mut codes = Vec::new();
    for t in tasks {
        codes.push(t.await.unwrap());
    }
    assert_eq!(codes.iter().filter(|c| **c == 401).count(), 5, "{codes:?}");
    assert_eq!(codes.iter().filter(|c| **c == 429).count(), 5, "{codes:?}");
}

#[tokio::test]
async fn impossible_names_never_touch_the_limiter() {
    let app = TestApp::new();
    app.account_cookie().await;
    for i in 0..8 {
        let r = app
            .call(
                "POST",
                "/api/v1/login",
                creds(&format!("not a name {i}"), "secret1"),
                &Auth::None,
            )
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (401, Some("bad_login"))
        );
    }
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds(&"n".repeat(500), "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 401);
    assert_eq!(app.state.login_limiter.len(), 0);
}

#[test]
fn limiter_map_is_capped_and_keeps_the_newest() {
    let l = LoginLimiter::new();
    for i in 0..3000 {
        assert!(l.try_begin(&format!("u{i}"), false, 1000 + i));
    }
    assert!(l.len() <= 1024, "{}", l.len());
    // the newest name is still tracked: 4 more tries fill it up to 5
    for _ in 0..4 {
        assert!(l.try_begin("u2999", false, 5000));
    }
    assert!(!l.try_begin("u2999", false, 5000));
}

#[test]
fn limiter_release_and_success_free_slots() {
    let l = LoginLimiter::new();
    for _ in 0..5 {
        assert!(l.try_begin("a", true, 10));
    }
    assert!(!l.try_begin("a", true, 11));
    l.release("a", 10);
    assert!(l.try_begin("a", true, 12));
    l.succeeded("a");
    assert_eq!(l.len(), 0);
}

#[tokio::test]
async fn credential_bodies_are_small() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let big = "x".repeat(5000);
    for (path, auth) in [
        ("/api/v1/login", Auth::None),
        ("/api/v1/setup", Auth::None),
        ("/api/v1/accounts", Auth::Cookie(cookie.clone())),
    ] {
        let r = app
            .call(
                "POST",
                path,
                Some(json!({"username": "a", "password": big})),
                &auth,
            )
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (413, Some("too_large")),
            "{path}"
        );
    }
}

#[tokio::test]
async fn the_dummy_hash_is_ready_at_startup() {
    let _app = TestApp::new();
    assert!(workoutd::auth::dummy_ready());
}

#[tokio::test]
async fn unknown_names_never_evict_an_accounts_lockout() {
    let app = TestApp::new();
    app.account_cookie().await;
    let login = async |name: &str, password: &str| {
        app.call("POST", "/api/v1/login", creds(name, password), &Auth::None)
            .await
    };
    for _ in 0..5 {
        assert_eq!(login("owner", "wrong1").await.status, 401);
    }
    app.clock.advance(1); // the account's entry is now the oldest one
    for i in 0..1100 {
        assert_eq!(login(&format!("u{i}"), "wrong1").await.status, 401);
    }
    let known = login("owner", "secret1").await;
    assert_eq!(
        (known.status, known.json["error"].as_str()),
        (429, Some("rate_limited"))
    );
    // an unknown name is refused with the very same answer
    for _ in 0..5 {
        assert_eq!(login("nobody", "wrong1").await.status, 401);
    }
    let unknown = login("nobody", "wrong1").await;
    assert_eq!((unknown.status, unknown.text), (known.status, known.text));
    app.clock.advance(900_001);
    assert_eq!(login("owner", "secret1").await.status, 200);
}
