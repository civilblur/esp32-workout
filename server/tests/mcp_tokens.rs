//! `GET`/`POST /api/v1/mcp-tokens` and `DELETE /api/v1/mcp-tokens/{id}`: MCP tokens are made, listed and removed
//! from a web session only, and an MCP token opens no `/api/v1` route.

mod common;

use common::{Auth, T0, TestApp, documented_endpoints};
use serde_json::json;

#[tokio::test]
async fn tokens_need_a_web_session() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let device = app.pair_with_cookie(&cookie, "board").await;
    let (_, mcp) = app.mcp_token(&cookie, "Claude").await;
    for auth in [Auth::None, Auth::Bearer(device), Auth::Bearer(mcp)] {
        for (method, path, body) in [
            ("GET", "/api/v1/mcp-tokens", None),
            ("POST", "/api/v1/mcp-tokens", Some(json!({"name": "x"}))),
            ("DELETE", "/api/v1/mcp-tokens/1", None),
        ] {
            let r = app.call(method, path, body, &auth).await;
            assert_eq!(r.status, 401, "{method} {path}: {}", r.text);
            assert_eq!(r.json["error"], "unauthorized");
        }
    }
    // Nothing was made or removed by those.
    let r = app
        .call("GET", "/api/v1/mcp-tokens", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.json["tokens"].as_array().unwrap().len(), 1);
}

#[tokio::test]
async fn made_listed_and_removed() {
    let app = TestApp::new();
    let cookie = Auth::Cookie(app.account_cookie().await);
    let r = app
        .call(
            "POST",
            "/api/v1/mcp-tokens",
            Some(json!({"name": " Claude Code "})),
            &cookie,
        )
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    assert_eq!(r.headers["cache-control"], "no-store");
    assert_eq!(r.json["name"], "Claude Code");
    assert_eq!(r.json["created_at_ms"], T0);
    let id = r.json["id"].as_i64().unwrap();
    let token = r.json["token"].as_str().unwrap();
    assert!(
        token.starts_with("sibyl_mcp_") && token.len() == 74,
        "{token}"
    );
    let keys: Vec<&String> = r.json.as_object().unwrap().keys().collect();
    assert_eq!(keys, ["created_at_ms", "id", "name", "token"]);

    let r = app.call("GET", "/api/v1/mcp-tokens", None, &cookie).await;
    assert_eq!(r.status, 200);
    assert_eq!(
        r.json,
        json!({"tokens": [{"id": id, "name": "Claude Code", "created_by": "owner", "created_at_ms": T0, "last_used_ms": null}]})
    );
    assert!(!r.text.contains(&token[10..]));

    let path = format!("/api/v1/mcp-tokens/{id}");
    let r = app.call("DELETE", &path, None, &cookie).await;
    assert_eq!(r.status, 204, "{}", r.text);
    let r = app.call("GET", "/api/v1/mcp-tokens", None, &cookie).await;
    assert_eq!(r.json, json!({"tokens": []}));
    let r = app.call("DELETE", &path, None, &cookie).await;
    assert_eq!(r.status, 204);
    let r = app
        .call("DELETE", "/api/v1/mcp-tokens/999", None, &cookie)
        .await;
    assert_eq!(r.status, 404);
    assert_eq!(r.json["error"], "not_found");
}

#[tokio::test]
async fn bad_names_are_422() {
    let app = TestApp::new();
    let cookie = Auth::Cookie(app.account_cookie().await);
    for name in [
        json!(""),
        json!("   "),
        json!("x".repeat(65)),
        json!("a\u{0007}b"),
    ] {
        let r = app
            .call(
                "POST",
                "/api/v1/mcp-tokens",
                Some(json!({ "name": name })),
                &cookie,
            )
            .await;
        assert_eq!(r.status, 422, "{name}: {}", r.text);
        assert_eq!(r.json["error"], "bad_name");
    }
    // Not a string, or no name: the body does not parse.
    let r = app
        .call(
            "POST",
            "/api/v1/mcp-tokens",
            Some(json!({"name": 5})),
            &cookie,
        )
        .await;
    assert_eq!(r.status, 422);
    assert_eq!(r.json["error"], "bad_json");
    let r = app.call("GET", "/api/v1/mcp-tokens", None, &cookie).await;
    assert_eq!(r.json, json!({"tokens": []}));
}

#[tokio::test]
async fn twenty_one_is_409() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    for i in 0..20 {
        app.mcp_token(&cookie, &format!("t{i}")).await;
    }
    let r = app
        .call(
            "POST",
            "/api/v1/mcp-tokens",
            Some(json!({"name": "one more"})),
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(r.status, 409, "{}", r.text);
    assert_eq!(r.json["error"], "too_many_tokens");
}

#[tokio::test]
async fn a_name_in_use_is_409_until_that_token_is_removed() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let (id, _) = app.mcp_token(&cookie, "Claude Code").await;
    let make = |name: &'static str| {
        let cookie = cookie.clone();
        let app = &app;
        async move {
            app.call(
                "POST",
                "/api/v1/mcp-tokens",
                Some(json!({ "name": name })),
                &Auth::Cookie(cookie),
            )
            .await
        }
    };
    // The name as stored: trimmed first.
    let r = make("  Claude Code ").await;
    assert_eq!(r.status, 409, "{}", r.text);
    assert_eq!(r.json["error"], "name_taken");
    // Another case is another name.
    assert_eq!(make("claude code").await.status, 201);
    let r = app
        .call(
            "DELETE",
            &format!("/api/v1/mcp-tokens/{id}"),
            None,
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(make("Claude Code").await.status, 201);
}

#[tokio::test]
async fn a_name_body_over_4_kib_is_413() {
    let app = TestApp::new();
    let cookie = Auth::Cookie(app.account_cookie().await);
    let body = format!(r#"{{"name":"x","pad":"{}"}}"#, "p".repeat(4096));
    let r = app
        .call_raw(
            "POST",
            "/api/v1/mcp-tokens",
            "application/json",
            body.into_bytes(),
            &cookie,
        )
        .await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "too_large");
}

#[tokio::test]
async fn a_cross_site_form_makes_no_token() {
    let app = TestApp::new();
    let cookie = Auth::Cookie(app.account_cookie().await);
    let r = app
        .call_raw(
            "POST",
            "/api/v1/mcp-tokens",
            "text/plain",
            br#"{"name":"evil"}"#.to_vec(),
            &cookie,
        )
        .await;
    assert_eq!(r.status, 415, "{}", r.text);
    assert_eq!(r.json["error"], "not_json");
    let r = app.call("GET", "/api/v1/mcp-tokens", None, &cookie).await;
    assert_eq!(r.json, json!({"tokens": []}));
}

#[tokio::test]
async fn an_mcp_token_opens_no_api_route() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let (_, token) = app.mcp_token(&cookie, "Claude").await;
    let mut closed = 0;
    for (method, path) in documented_endpoints() {
        let body = (method == "POST" || method == "PUT").then(|| json!({}));
        let none = app
            .call(method.as_str(), &path, body.clone(), &Auth::None)
            .await;
        if none.status != 401 {
            continue;
        }
        closed += 1;
        let r = app
            .call(method.as_str(), &path, body, &Auth::Bearer(token.clone()))
            .await;
        assert_eq!(
            r.status, 401,
            "{method} {path} opened with an MCP token: {}",
            r.text
        );
    }
    assert!(closed >= 20, "only {closed} routes need a credential");
    // The token routes are in the table.
    let rows = documented_endpoints();
    assert!(
        rows.iter()
            .any(|(m, p)| m == "GET" && p == "/api/v1/mcp-tokens")
    );
    assert!(
        rows.iter()
            .any(|(m, p)| m == "POST" && p == "/api/v1/mcp-tokens")
    );
    assert!(
        rows.iter()
            .any(|(m, p)| m == "DELETE" && p == "/api/v1/mcp-tokens/1")
    );
}
