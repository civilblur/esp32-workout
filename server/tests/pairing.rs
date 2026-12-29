mod common;
use common::{Auth, T0, TestApp, fixture, temp_dir};
use serde_json::{Value, json};
use workoutd::ids::sha256_hex;
use workoutd::slices::db::seams::with_connection;

async fn code(app: &TestApp, cookie: &str) -> String {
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

async fn pair(app: &TestApp, code: &str, name: &str) -> common::Resp {
    app.call(
        "POST",
        "/api/v1/pair",
        Some(json!({"code": code, "name": name})),
        &Auth::None,
    )
    .await
}

fn wrong_of(code: &str) -> String {
    if code == "000000" { "000001" } else { "000000" }.to_string()
}

fn same_shape(a: &Value, b: &Value) -> bool {
    match (a, b) {
        (Value::Object(x), Value::Object(y)) => {
            x.len() == y.len()
                && x.iter()
                    .all(|(k, v)| y.get(k).is_some_and(|w| same_shape(v, w)))
        }
        (Value::String(_), Value::String(_)) | (Value::Number(_), Value::Number(_)) => true,
        (Value::Bool(_), Value::Bool(_)) | (Value::Null, Value::Null) => true,
        (Value::Array(_), Value::Array(_)) => true,
        _ => false,
    }
}

#[tokio::test]
async fn pairing_code_trades_for_a_token() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = app
        .call(
            "POST",
            "/api/v1/pairing-codes",
            None,
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 201);
    let c = r.json["code"].as_str().unwrap().to_string();
    assert!(c.len() == 6 && c.bytes().all(|b| b.is_ascii_digit()), "{c}");
    assert_eq!(r.json["expires_at_ms"], T0 + 600_000);

    let r = pair(&app, &c, "SIBYL 4848S040").await;
    assert_eq!(r.status, 201, "{}", r.text);
    let token = r.json["token"].as_str().unwrap().to_string();
    assert_eq!(token.len(), 64);
    assert!(
        token
            .bytes()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
    );
    assert_eq!(r.json["device_id"], 1);
    assert!(same_shape(&r.json, &fixture("pair-response.json")));

    let r = app
        .call("GET", "/api/v1/device", None, &Auth::Bearer(token.clone()))
        .await;
    assert_eq!(r.status, 200);
    assert_eq!(r.json, json!({"device_id": 1, "name": "SIBYL 4848S040"}));

    let r = pair(&app, &c, "again").await;
    assert_eq!(r.status, 401);
    assert_eq!(r.json["error"], "bad_code");

    // Only the hash is stored: dump the in-memory store and look for the token's text.
    let dump = temp_dir().join("dump.db");
    with_connection(&app.state.slices.db, |conn| {
        conn.execute("VACUUM INTO ?1", [dump.to_str().unwrap()])
            .unwrap();
        let h: String = conn
            .query_row("SELECT token_hash FROM devices WHERE id = 1", [], |r| {
                r.get(0)
            })
            .unwrap();
        assert_eq!(h, sha256_hex(&token));
    });
    let bytes = std::fs::read(&dump).unwrap();
    assert!(!bytes.windows(token.len()).any(|w| w == token.as_bytes()));
}

#[tokio::test]
async fn code_expires_after_ten_minutes() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let c = code(&app, &cookie).await;
    app.clock.advance(600_001);
    let r = pair(&app, &c, "late").await;
    assert_eq!(r.status, 401);
    assert_eq!(r.json["error"], "bad_code");
}

#[tokio::test]
async fn five_wrong_codes_void_the_code() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let c = code(&app, &cookie).await;
    for _ in 0..5 {
        let r = pair(&app, &wrong_of(&c), "x").await;
        assert_eq!(r.status, 401);
    }
    let r = pair(&app, &c, "x").await;
    assert_eq!(r.status, 401);
    assert_eq!(r.json["error"], "bad_code");
    let c2 = code(&app, &cookie).await;
    assert_eq!(pair(&app, &c2, "x").await.status, 201);
}

#[tokio::test]
async fn a_new_code_replaces_the_old() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let c1 = code(&app, &cookie).await;
    let mut c2 = code(&app, &cookie).await;
    while c2 == c1 {
        c2 = code(&app, &cookie).await;
    }
    assert_eq!(pair(&app, &c1, "x").await.status, 401);
    assert_eq!(pair(&app, &c2, "x").await.status, 201);
}

#[tokio::test]
async fn pairing_codes_need_a_web_login() {
    let app = TestApp::new();
    let r = app
        .call("POST", "/api/v1/pairing-codes", None, &Auth::None)
        .await;
    assert_eq!(r.status, 401);
    let token = app.device_token("dev").await;
    let r = app
        .call("POST", "/api/v1/pairing-codes", None, &Auth::Bearer(token))
        .await;
    assert_eq!(r.status, 401);
}

#[tokio::test]
async fn revoked_device_is_locked_out() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "SIBYL").await;
    let web = Auth::Cookie(cookie);
    let dev = Auth::Bearer(token);
    assert_eq!(
        app.call("GET", "/api/v1/device", None, &dev).await.status,
        200
    );
    let r = app.call("GET", "/api/v1/devices", None, &web).await;
    assert_eq!(r.status, 200);
    let d = &r.json["devices"][0];
    assert_eq!(r.json["devices"].as_array().unwrap().len(), 1);
    assert_eq!(d["id"], 1);
    assert_eq!(d["name"], "SIBYL");
    assert_eq!(d["revoked"], false);
    assert_eq!(d["last_seen_ms"], T0);
    assert_eq!(d["created_at_ms"], T0);

    assert_eq!(
        app.call("DELETE", "/api/v1/devices/1", None, &web)
            .await
            .status,
        204
    );
    assert_eq!(
        app.call("GET", "/api/v1/device", None, &dev).await.status,
        401
    );
    let r = app.call("GET", "/api/v1/devices", None, &web).await;
    assert_eq!(r.json["devices"][0]["revoked"], true);
    assert_eq!(
        app.call("DELETE", "/api/v1/devices/1", None, &web)
            .await
            .status,
        204
    );
    let r = app.call("DELETE", "/api/v1/devices/99", None, &web).await;
    assert_eq!(r.status, 404);
    assert_eq!(r.json["error"], "not_found");
    // device tokens cannot manage devices
    assert_eq!(
        app.call("GET", "/api/v1/devices", None, &dev).await.status,
        401
    );
}

#[tokio::test]
async fn bad_device_name() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let c = code(&app, &cookie).await;
    for name in [String::new(), "x".repeat(65)] {
        let r = pair(&app, &c, &name).await;
        assert_eq!(r.status, 422);
        assert_eq!(r.json["error"], "bad_name");
    }
    assert_eq!(pair(&app, &c, &"x".repeat(64)).await.status, 201);
}

#[tokio::test]
async fn bad_name_does_not_count_as_a_wrong_code() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let c = code(&app, &cookie).await;
    for _ in 0..6 {
        assert_eq!(pair(&app, &c, "").await.status, 422);
    }
    assert_eq!(pair(&app, &c, "ok").await.status, 201);
}

#[tokio::test]
async fn bearer_edge_cases() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let upper = token.to_uppercase();
    let r = app
        .call("GET", "/api/v1/device", None, &Auth::Bearer(upper))
        .await;
    assert_eq!(r.status, 401);
    let r = app
        .call("GET", "/api/v1/device", None, &Auth::Bearer("ab".into()))
        .await;
    assert_eq!(r.status, 401);
    let r = app.call("GET", "/api/v1/device", None, &Auth::None).await;
    assert_eq!(r.status, 401);
    // a web cookie is the wrong kind for a device route
    let r = app
        .call("GET", "/api/v1/device", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 401);
}

#[tokio::test]
async fn bad_device_id_in_path_is_a_json_404() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = app
        .call("DELETE", "/api/v1/devices/abc", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 404);
    assert_eq!(r.json["error"], "not_found");
}
