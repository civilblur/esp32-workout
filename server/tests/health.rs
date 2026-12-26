mod common;
use common::{Auth, TestApp};
use serde_json::json;

#[tokio::test]
async fn health_names_the_server() {
    let r = TestApp::new()
        .call("GET", "/api/v1/health", None, &Auth::None)
        .await;
    assert_eq!(r.status, 200);
    assert_eq!(
        r.json,
        json!({"ok": true, "name": "SIBYL SYSTEM OS", "version": env!("CARGO_PKG_VERSION")})
    );
}

#[tokio::test]
async fn root_and_unknown_pages_serve_the_placeholder() {
    let app = TestApp::new();
    for p in ["/", "/stats", "/a/b"] {
        let r = app.call("GET", p, None, &Auth::None).await;
        assert_eq!(r.status, 200, "{p}");
        assert!(
            r.headers["content-type"]
                .to_str()
                .unwrap()
                .starts_with("text/html")
        );
        assert!(r.text.contains("SIBYL SYSTEM OS"));
    }
}

#[tokio::test]
async fn unknown_api_path_is_json_404() {
    let app = TestApp::new();
    let r = app.call("GET", "/api/v1/nope", None, &Auth::None).await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (404, Some("not_found"))
    );
}

#[tokio::test]
async fn non_get_on_a_page_path_is_json_404() {
    let app = TestApp::new();
    let r = app
        .call("POST", "/stats", Some(json!({})), &Auth::None)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (404, Some("not_found"))
    );
}

#[tokio::test]
async fn wrong_method_gets_the_error_shape() {
    let app = TestApp::new();
    for (method, path) in [
        ("DELETE", "/api/v1/health"),
        ("GET", "/api/v1/login"),
        ("PUT", "/api/v1/password"),
        ("GET", "/api/v1/accounts/guest"),
    ] {
        let r = app.call(method, path, None, &Auth::None).await;
        assert_eq!(
            (r.status, r.json),
            (
                405,
                json!({"error": "method_not_allowed", "detail": "method not allowed on this path"})
            ),
            "{method} {path}"
        );
    }
}

#[tokio::test]
async fn server_time_header_on_every_reply() {
    let app = TestApp::new();
    app.clock.set(1_797_872_520_000);
    for (path, status) in [
        ("/api/v1/health", 200),
        ("/api/v1/nope", 404),
        ("/api/v1/me", 401),
        ("/api/v1/login", 405),
        ("/", 200),
    ] {
        let r = app.call("GET", path, None, &Auth::None).await;
        assert_eq!(r.status, status, "{path}");
        assert_eq!(
            r.headers
                .get("x-server-time-ms")
                .and_then(|v| v.to_str().ok()),
            Some("1797872520000"),
            "{path}"
        );
    }
}
