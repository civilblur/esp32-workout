//! A session that ends takes with it what it had started: pairing codes, and requests that passed auth before.
mod common;
use axum::body::{Body, Bytes};
use axum::extract::State;
use axum::http::Request;
use common::{Auth, T0, TestApp, cookie_pair, hex_id};
use http_body_util::{BodyExt, Full};
use serde_json::{Value, json};
use tower::ServiceExt;
use workoutd::api::extract::PathParam;
use workoutd::api::{accounts as account_api, pairing as pairing_api, router};
use workoutd::auth::AccountAuth;
use workoutd::slices::accounts::store as accounts;

async fn login(app: &TestApp, user: &str, password: &str) -> String {
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            Some(json!({"username": user, "password": password})),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    cookie_pair(&r.headers)
}

async fn add_account(app: &TestApp, by: &str, name: &str) -> String {
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            Some(json!({"username": name, "password": "secret1"})),
            &Auth::Cookie(by.into()),
        )
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    login(app, name, "secret1").await
}

async fn issue(app: &TestApp, cookie: &str) -> String {
    let r = app
        .call(
            "POST",
            "/api/v1/pairing-codes",
            None,
            &Auth::Cookie(cookie.into()),
        )
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    r.json["code"].as_str().unwrap().to_string()
}

async fn pair_status(app: &TestApp, code: &str) -> u16 {
    app.call(
        "POST",
        "/api/v1/pair",
        Some(json!({"code": code, "name": "dev"})),
        &Auth::None,
    )
    .await
    .status
}

async fn remove(app: &TestApp, by: &str, name: &str) {
    let path = format!("/api/v1/accounts/{name}");
    let r = app
        .call("DELETE", &path, None, &Auth::Cookie(by.into()))
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
}

/// What the auth extractor made of a cookie, to hand to a handler after the session has ended.
fn auth_of(app: &TestApp, cookie: &str) -> AccountAuth {
    let token = cookie.strip_prefix("sibyl_session=").unwrap();
    let session_hash = workoutd::ids::sha256_hex(token);
    let (account_id, username, expires_at_ms) =
        accounts::session_account(&app.state.store.lock(), &session_hash, T0)
            .unwrap()
            .expect("a live session");
    AccountAuth {
        account_id,
        username,
        session_hash,
        expires_at_ms,
    }
}

#[tokio::test]
async fn a_password_change_kills_the_codes_of_the_ended_sessions() {
    let app = TestApp::new();
    let a = app.account_cookie().await;
    let b = login(&app, "owner", "secret1").await;
    let code = issue(&app, &a).await;
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            Some(json!({"current_password": "secret1", "new_password": "secret2"})),
            &Auth::Cookie(b.clone()),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(pair_status(&app, &code).await, 401);
    // the session that changed it keeps working
    let code = issue(&app, &b).await;
    assert_eq!(pair_status(&app, &code).await, 201);
}

#[tokio::test]
async fn a_logout_kills_its_code() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let code = issue(&app, &cookie).await;
    app.call("POST", "/api/v1/logout", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(pair_status(&app, &code).await, 401);
}

#[tokio::test]
async fn a_removal_kills_only_the_removed_accounts_code() {
    let app = TestApp::new();
    let owner = app.account_cookie().await;
    let x = add_account(&app, &owner, "x").await;
    let code = issue(&app, &x).await;
    remove(&app, &owner, "x").await;
    assert_eq!(pair_status(&app, &code).await, 401);

    add_account(&app, &owner, "x").await;
    let code = issue(&app, &owner).await;
    remove(&app, &owner, "x").await;
    assert_eq!(pair_status(&app, &code).await, 201);
}

#[tokio::test]
async fn an_ended_session_gets_no_code() {
    let app = TestApp::new();
    let owner = app.account_cookie().await;
    let x = add_account(&app, &owner, "x").await;
    let stale = auth_of(&app, &x);
    let code = issue(&app, &owner).await;
    remove(&app, &owner, "x").await;
    let err = pairing_api::issue_code(stale, State(app.state.clone()))
        .await
        .expect_err("refused");
    assert_eq!((err.status.as_u16(), err.code), (401, "unauthorized"));
    // and it did not replace the live one
    assert_eq!(pair_status(&app, &code).await, 201);
}

/// Both requests passed auth before either removal ran.
#[tokio::test]
async fn two_accounts_removing_each_other_leave_one() {
    for first in ["owner", "guest"] {
        let app = TestApp::new();
        let owner = app.account_cookie().await;
        let guest = add_account(&app, &owner, "guest").await;
        let (a, b) = (auth_of(&app, &owner), auth_of(&app, &guest));
        let ((winner, loser), target) = if first == "owner" {
            ((a, b), "guest")
        } else {
            ((b, a), "owner")
        };
        let survivor = winner.username.clone();
        let status = account_api::remove(
            winner,
            State(app.state.clone()),
            PathParam(target.to_string()),
        )
        .await
        .expect("removed");
        assert_eq!(status.as_u16(), 204);
        let err = account_api::remove(loser, State(app.state.clone()), PathParam(survivor.clone()))
            .await
            .expect_err("refused");
        assert_eq!((err.status.as_u16(), err.code), (401, "unauthorized"));
        let names = accounts::list(&app.state.store.lock()).unwrap();
        assert_eq!(names, std::slice::from_ref(&survivor));
        login(&app, &survivor, "secret1").await;
    }
}

/// The body is read after auth, so a change made while it is read lands between the two.
#[tokio::test]
async fn a_write_whose_session_ended_stores_nothing() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(1);
    let body = json!({"records": [{"id": id, "kind": "exercise", "hidden": false,
        "data": {"name": "Row"}, "base_change_no": 0}]});
    let store = app.state.store.clone();
    let body = Full::new(Bytes::from(serde_json::to_vec(&body).unwrap())).map_frame(move |f| {
        store
            .lock()
            .execute("DELETE FROM web_sessions", [])
            .unwrap();
        f
    });
    let req = Request::builder()
        .method("POST")
        .uri("/api/v1/records")
        .header("content-type", "application/json")
        .header("cookie", cookie)
        .body(Body::new(body))
        .unwrap();
    let resp = router(app.state.clone()).oneshot(req).await.unwrap();
    assert_eq!(resp.status().as_u16(), 401);
    let bytes = resp.into_body().collect().await.unwrap().to_bytes();
    let json: Value = serde_json::from_slice(&bytes).unwrap();
    assert_eq!(json["error"], "unauthorized");
    let stored: i64 = app
        .state
        .store
        .lock()
        .query_row("SELECT COUNT(*) FROM records WHERE id = ?1", [&id], |r| {
            r.get(0)
        })
        .unwrap();
    assert_eq!(stored, 0);
}
