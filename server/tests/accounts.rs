mod common;
use common::{Auth, T0, TestApp, cookie_pair};
use serde_json::json;
use std::future::Future;
use std::sync::atomic::{AtomicU64, Ordering};
use workoutd::auth::SESSION_MS;
use workoutd::slices::accounts::store as accounts;

fn creds(u: &str, p: &str) -> Option<serde_json::Value> {
    Some(json!({"username": u, "password": p}))
}

/// What `/setup`, `/login` and `/me` answer.
fn session_reply(username: &str, expires_at_ms: i64) -> serde_json::Value {
    json!({"username": username, "expires_at_ms": expires_at_ms})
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
    assert_eq!(r.json, session_reply("owner", T0 + SESSION_MS));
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
    assert_eq!(r.json, session_reply("owner", T0 + SESSION_MS));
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
        // A browser folds `.` and `..` out of a path, so such an account could never be removed.
        (".", "secret1", "bad_username"),
        ("..", "secret1", "bad_username"),
        ("...", "secret1", "bad_username"),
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

async fn guest_cookie(app: &TestApp, owner: &Auth) -> String {
    let r = app
        .call("POST", "/api/v1/accounts", creds("guest", "secret1"), owner)
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    login_cookie(app, "guest", "secret1").await
}

async fn login_cookie(app: &TestApp, user: &str, password: &str) -> String {
    let r = app
        .call("POST", "/api/v1/login", creds(user, password), &Auth::None)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    cookie_pair(&r.headers)
}

fn change(current: &str, new: &str) -> Option<serde_json::Value> {
    Some(json!({"current_password": current, "new_password": new}))
}

fn error_of(r: &common::Resp) -> (u16, Option<&str>) {
    (r.status, r.json["error"].as_str())
}

async fn me_status(app: &TestApp, cookie: &str) -> u16 {
    app.call("GET", "/api/v1/me", None, &Auth::Cookie(cookie.to_string()))
        .await
        .status
}

#[tokio::test]
async fn password_change_needs_the_current_password() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let send = async |body| app.call("POST", "/api/v1/password", body, &auth).await;
    let r = send(change("wrong1", "secret2")).await;
    assert_eq!(error_of(&r), (401, Some("bad_login")));
    // the current password is checked before the new one
    let r = send(change("wrong1", "abc")).await;
    assert_eq!(error_of(&r), (401, Some("bad_login")));
    for bad in ["abc".to_string(), "p".repeat(129)] {
        let r = send(change("secret1", &bad)).await;
        assert_eq!(error_of(&r), (422, Some("bad_password")));
    }
    let r = send(change("secret1", "secret2")).await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(app.state.login_limiter.len(), 0);
    login_cookie(&app, "owner", "secret2").await;
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(error_of(&r), (401, Some("bad_login")));
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            change("secret2", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(error_of(&r), (401, Some("unauthorized")));
}

#[tokio::test]
async fn password_change_ends_other_sessions() {
    let app = TestApp::new();
    let c1 = app.account_cookie().await;
    let c2 = login_cookie(&app, "owner", "secret1").await;
    let guest = guest_cookie(&app, &Auth::Cookie(c1.clone())).await;
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            change("secret1", "secret2"),
            &Auth::Cookie(c1.clone()),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(me_status(&app, &c1).await, 200);
    assert_eq!(me_status(&app, &c2).await, 401);
    assert_eq!(me_status(&app, &guest).await, 200);
}

#[tokio::test]
async fn wrong_current_passwords_are_rate_limited() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let send = async |body| app.call("POST", "/api/v1/password", body, &auth).await;
    for _ in 0..5 {
        let r = send(change("wrong1", "secret2")).await;
        assert_eq!(error_of(&r), (401, Some("bad_login")));
    }
    let r = send(change("secret1", "secret2")).await;
    assert_eq!(error_of(&r), (429, Some("rate_limited")));
    // the same limiter guards the login
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    assert_eq!(error_of(&r), (429, Some("rate_limited")));
}

#[tokio::test]
async fn a_refused_new_password_is_not_a_wrong_guess() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    for _ in 0..8 {
        let r = app
            .call("POST", "/api/v1/password", change("secret1", "abc"), &auth)
            .await;
        assert_eq!(error_of(&r), (422, Some("bad_password")));
    }
}

#[tokio::test]
async fn password_change_needs_json() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let body = serde_json::to_vec(&change("secret1", "secret2")).unwrap();
    for content_type in ["text/plain", "application/x-www-form-urlencoded", ""] {
        let r = app
            .call_raw(
                "POST",
                "/api/v1/password",
                content_type,
                body.clone(),
                &auth,
            )
            .await;
        assert_eq!(error_of(&r), (415, Some("not_json")), "{content_type}");
    }
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            change("secret1", &"x".repeat(5000)),
            &auth,
        )
        .await;
    assert_eq!(error_of(&r), (413, Some("too_large")));
    login_cookie(&app, "owner", "secret1").await;
}

#[tokio::test]
async fn remove_account() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    let guest = guest_cookie(&app, &owner).await;
    let guest2 = login_cookie(&app, "guest", "secret1").await;
    let r = app
        .call("DELETE", "/api/v1/accounts/guest", None, &owner)
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    let r = app.call("GET", "/api/v1/accounts", None, &owner).await;
    assert_eq!(r.json, json!({"accounts": ["owner"]}));
    assert_eq!(me_status(&app, &guest).await, 401);
    assert_eq!(me_status(&app, &guest2).await, 401);
    let r = app.call("GET", "/api/v1/me", None, &owner).await;
    assert_eq!(r.json, session_reply("owner", T0 + SESSION_MS));
    // a new account under the removed id inherits no session
    let r = app
        .call("POST", "/api/v1/accounts", creds("late", "secret1"), &owner)
        .await;
    assert_eq!(r.status, 201);
    assert_eq!(me_status(&app, &guest).await, 401);
}

#[tokio::test]
async fn cannot_remove_yourself() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    for path in ["/api/v1/accounts/owner", "/api/v1/accounts/Owner"] {
        let r = app.call("DELETE", path, None, &owner).await;
        assert_eq!(error_of(&r), (409, Some("cannot_remove_self")), "{path}");
    }
    let r = app.call("GET", "/api/v1/me", None, &owner).await;
    assert_eq!(r.status, 200);
}

#[tokio::test]
async fn removing_an_unknown_account_is_404() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    let r = app
        .call("DELETE", "/api/v1/accounts/nobody", None, &owner)
        .await;
    assert_eq!(error_of(&r), (404, Some("not_found")));
    let r = app
        .call("DELETE", "/api/v1/accounts/owner", None, &Auth::None)
        .await;
    assert_eq!(error_of(&r), (401, Some("unauthorized")));
}

/// On the single test worker a task that only yields runs many times while a hash runs elsewhere (from dozens on a
/// loaded machine to thousands), and not at all when the hash blocks the worker.
async fn yields_during<T>(work: impl Future<Output = T>) -> (T, u64) {
    let n = Arc::new(AtomicU64::new(0));
    let counter = n.clone();
    let ticker = tokio::spawn(async move {
        loop {
            counter.fetch_add(1, Ordering::SeqCst);
            tokio::task::yield_now().await;
        }
    });
    let out = work.await;
    ticker.abort();
    (out, n.load(Ordering::SeqCst))
}

#[tokio::test]
async fn argon2_runs_off_the_async_worker() {
    let app = TestApp::new();
    let token = app.setup_token();
    let (r, n) = yields_during(app.call(
        "POST",
        "/api/v1/setup",
        Some(json!({"username": "owner", "password": "secret1", "setup_token": token})),
        &Auth::None,
    ))
    .await;
    assert_eq!(r.status, 201);
    assert!(n > 10, "setup: {n}");
    let mut auth = Auth::Cookie(cookie_pair(&r.headers));
    for (what, path, body, want) in [
        ("login", "/api/v1/login", creds("owner", "secret1"), 200),
        (
            "unknown name",
            "/api/v1/login",
            creds("nobody", "secret1"),
            401,
        ),
        (
            "impossible name",
            "/api/v1/login",
            creds("a b", "secret1"),
            401,
        ),
        ("create", "/api/v1/accounts", creds("guest", "secret1"), 201),
        (
            "change",
            "/api/v1/password",
            change("secret1", "secret2"),
            204,
        ),
    ] {
        let (r, n) = yields_during(app.call("POST", path, body, &auth)).await;
        assert_eq!(r.status, want, "{what}: {}", r.text);
        assert!(n > 10, "{what}: {n}");
        // A login ends the session whose cookie came with it: go on with the new one.
        if r.headers.contains_key("set-cookie") {
            auth = Auth::Cookie(cookie_pair(&r.headers));
        }
    }
}

/// Runs `change_store` while the request is waiting for its hash: `join!` polls the request first, which runs up
/// to the hand-off to the blocking pool.
async fn during_the_hash(
    request: impl Future<Output = common::Resp>,
    change_store: impl FnOnce(),
) -> common::Resp {
    tokio::join!(request, async { change_store() }).0
}

/// Removes `name` and creates `late`, which SQLite gives the same id.
fn replace_account(app: &TestApp, name: &str) {
    let conn = app.state.store.lock();
    let (old, _) = accounts::find(&conn, name).unwrap().unwrap();
    assert!(accounts::remove(&conn, name).unwrap());
    let new = accounts::create(&conn, "late", "no-such-hash", T0).unwrap();
    assert_eq!(new, Some(old), "the id is reused");
}

fn sessions_of(app: &TestApp, name: &str) -> i64 {
    app.state
        .store
        .lock()
        .query_row(
            "SELECT COUNT(*) FROM web_sessions s JOIN accounts a ON a.id = s.account_id \
             WHERE a.username = ?1",
            [name],
            |r| r.get(0),
        )
        .unwrap()
}

#[tokio::test]
async fn a_login_in_flight_gets_no_session_on_another_account() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    guest_cookie(&app, &owner).await;
    let r = during_the_hash(
        app.call(
            "POST",
            "/api/v1/login",
            creds("guest", "secret1"),
            &Auth::None,
        ),
        || replace_account(&app, "guest"),
    )
    .await;
    assert_eq!(error_of(&r), (401, Some("bad_login")));
    assert_eq!(sessions_of(&app, "late"), 0);
}

#[tokio::test]
async fn a_login_in_flight_does_not_outlive_a_password_change() {
    let app = TestApp::new();
    app.account_cookie().await;
    let r = during_the_hash(
        app.call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        ),
        || {
            let conn = app.state.store.lock();
            let (id, _) = accounts::find(&conn, "owner").unwrap().unwrap();
            accounts::set_password(&conn, id, "another-hash").unwrap();
        },
    )
    .await;
    assert_eq!(error_of(&r), (401, Some("bad_login")));
    assert_eq!(sessions_of(&app, "owner"), 1);
}

#[tokio::test]
async fn a_password_change_in_flight_never_touches_another_account() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    let guest = Auth::Cookie(guest_cookie(&app, &owner).await);
    let r = during_the_hash(
        app.call(
            "POST",
            "/api/v1/password",
            change("secret1", "secret2"),
            &guest,
        ),
        || replace_account(&app, "guest"),
    )
    .await;
    assert_eq!(error_of(&r), (401, Some("unauthorized")));
    let (_, phc) = accounts::find(&app.state.store.lock(), "late")
        .unwrap()
        .unwrap();
    assert_eq!(phc, "no-such-hash");
}

#[tokio::test]
async fn a_removed_account_cannot_finish_adding_one() {
    let app = TestApp::new();
    let owner = Auth::Cookie(app.account_cookie().await);
    let guest = Auth::Cookie(guest_cookie(&app, &owner).await);
    let r = during_the_hash(
        app.call(
            "POST",
            "/api/v1/accounts",
            creds("backdoor", "secret1"),
            &guest,
        ),
        || {
            accounts::remove(&app.state.store.lock(), "guest").unwrap();
        },
    )
    .await;
    assert_eq!(error_of(&r), (401, Some("unauthorized")));
    let names = accounts::list(&app.state.store.lock()).unwrap();
    assert_eq!(names, ["owner"]);
}

/// The first account goes through the same name check.
#[tokio::test]
async fn the_first_account_cannot_be_named_with_dots_only() {
    let app = TestApp::new();
    for name in [".", "..", "..."] {
        let body =
            json!({"username": name, "password": "secret1", "setup_token": app.setup_token()});
        let r = app
            .call("POST", "/api/v1/setup", Some(body), &Auth::None)
            .await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (422, Some("bad_username")),
            "{name:?}"
        );
    }
    let r = app.call("GET", "/api/v1/setup", None, &Auth::None).await;
    assert_eq!(r.json, json!({"needs_setup": true}));
}

/// What a browser makes of `/accounts/.` and `/accounts/..`: neither removes anything.
#[tokio::test]
async fn a_folded_delete_path_removes_nothing() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    app.call("POST", "/api/v1/accounts", creds("sam", "secret1"), &auth)
        .await;
    let before = app.call("GET", "/api/v1/accounts", None, &auth).await.json;
    for path in ["/api/v1/accounts/", "/api/v1/", "/api/v1/accounts"] {
        let r = app.call("DELETE", path, None, &auth).await;
        assert!(matches!(r.status, 404 | 405), "{path}: {}", r.status);
    }
    let after = app.call("GET", "/api/v1/accounts", None, &auth).await.json;
    assert_eq!(before, after);
}

#[tokio::test]
async fn a_login_ends_the_session_it_replaces_and_says_when_its_own_ends() {
    let app = TestApp::new();
    let first = app.account_cookie().await;
    let other = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::None,
        )
        .await;
    let other = cookie_pair(&other.headers);
    app.clock.advance(1_000);
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "secret1"),
            &Auth::Cookie(first.clone()),
        )
        .await;
    assert_eq!(r.json, session_reply("owner", T0 + 1_000 + SESSION_MS));
    let second = cookie_pair(&r.headers);
    let me = |cookie: String| {
        let app = &app;
        async move {
            app.call("GET", "/api/v1/me", None, &Auth::Cookie(cookie))
                .await
        }
    };
    assert_eq!(me(first).await.status, 401);
    // The expiry is the session's own: asking does not move it.
    app.clock.advance(1_000);
    assert_eq!(
        me(second).await.json,
        session_reply("owner", T0 + 1_000 + SESSION_MS)
    );
    // Only the session the cookie named.
    assert_eq!(me(other).await.status, 200);
}

#[tokio::test]
async fn a_refused_login_keeps_the_session_it_came_with() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            creds("owner", "wrong1"),
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 401);
    let r = app
        .call("GET", "/api/v1/me", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 200);
}
