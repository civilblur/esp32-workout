//! Its own test binary: it takes every argon2 slot of the process.
mod common;
use common::{Auth, TestApp, cookie_pair};
use serde_json::json;
use workoutd::slices::accounts::ARGON2_SLOTS;

#[tokio::test]
async fn a_request_that_cannot_get_a_hash_slot_is_503_busy() {
    let app = TestApp::new();
    let auth = Auth::Cookie(app.account_cookie().await);
    let all = u32::try_from(ARGON2_SLOTS.available_permits()).unwrap();
    let held = ARGON2_SLOTS.acquire_many(all).await.unwrap();

    let login = |name: &str| {
        app.call(
            "POST",
            "/api/v1/login",
            Some(json!({"username": name, "password": "secret1"})),
            &Auth::None,
        )
    };
    let add = app.call(
        "POST",
        "/api/v1/accounts",
        Some(json!({"username": "guest", "password": "secret1"})),
        &auth,
    );
    let change = app.call(
        "POST",
        "/api/v1/password",
        Some(json!({"current_password": "secret1", "new_password": "secret2"})),
        &auth,
    );
    // All at once, so the test waits out the limit once. Four attempts at `owner` leave one in the limiter.
    let replies = tokio::join!(
        login("owner"),
        login("owner"),
        login("owner"),
        login("nobody"),
        login("a b"),
        add,
        change
    );
    let (a, b, c, d, e, f, g) = replies;
    for r in [a, b, c, d, e, f, g] {
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (503, Some("busy")),
            "{}",
            r.text
        );
    }
    drop(held);
    // none of them counted as a wrong guess
    assert_eq!(
        workoutd::slices::accounts::seams::login_limiter(&app.state.slices.accounts).len(),
        0
    );
    let r = login("owner").await;
    assert_eq!(r.status, 200, "{}", r.text);
    cookie_pair(&r.headers);
}
