//! The contract guard: every endpoint `protocol/README.md` documents is routed with its method, so a refactor that
//! drops or re-methods a route fails here.

mod common;

use axum::http::Method;
use common::{Auth, TestApp, documented_endpoints};

#[tokio::test]
async fn every_documented_endpoint_is_routed() {
    let app = TestApp::new();
    let endpoints = documented_endpoints();
    assert!(
        endpoints.len() >= 36,
        "the Endpoints table parsed to only {} rows",
        endpoints.len()
    );
    for (method, path) in &endpoints {
        let body =
            (*method == Method::POST || *method == Method::PUT).then(|| serde_json::json!({}));
        let r = app.call(method.as_str(), path, body, &Auth::None).await;
        assert_ne!(
            r.status, 405,
            "{method} {path} is not routed with its method: {}",
            r.text
        );
        assert!(
            !(r.status == 404 && r.json["detail"] == "no such path"),
            "{method} {path} is not routed: {}",
            r.text
        );
    }
    let r = app
        .call("GET", "/api/v1/sounds/chime/1.wav", None, &Auth::None)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
}
