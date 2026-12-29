//! `POST /mcp`: the transport of both MCP eras, the token, and the request checks (spec "Transport").

mod common;

use common::{Auth, Resp, TestApp};
use serde_json::{Value, json};

const MODERN: &str = "2026-07-28";

/// A server with an account and a live MCP token.
async fn app_with_token() -> (TestApp, String, String) {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let (_, token) = app.mcp_token(&cookie, "Claude").await;
    (app, cookie, token)
}

fn meta() -> Value {
    json!({"io.modelcontextprotocol/protocolVersion": MODERN,
           "io.modelcontextprotocol/clientCapabilities": {},
           "io.modelcontextprotocol/clientInfo": {"name": "test", "version": "1"}})
}

async fn post(app: &TestApp, token: &str, body: Value, headers: &[(&str, &str)]) -> Resp {
    app.call_raw_with(
        "POST",
        "/mcp",
        "application/json",
        serde_json::to_vec(&body).unwrap(),
        &Auth::Bearer(token.to_string()),
        headers,
    )
    .await
}

/// A modern request with its mirrored headers.
async fn modern(app: &TestApp, token: &str, method: &str, mut params: Value) -> Resp {
    params["_meta"] = meta();
    let name = params["name"].as_str().map(str::to_string);
    let mut headers = vec![("mcp-protocol-version", MODERN), ("mcp-method", method)];
    if let Some(n) = &name {
        headers.push(("mcp-name", n.as_str()));
    }
    post(
        app,
        token,
        json!({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}),
        &headers,
    )
    .await
}

async fn legacy(
    app: &TestApp,
    token: &str,
    method: &str,
    params: Value,
    version: Option<&str>,
) -> Resp {
    let headers: Vec<(&str, &str)> = version
        .map(|v| ("mcp-protocol-version", v))
        .into_iter()
        .collect();
    post(
        app,
        token,
        json!({"jsonrpc": "2.0", "id": "a", "method": method, "params": params}),
        &headers,
    )
    .await
}

fn rpc_code(r: &Resp) -> i64 {
    r.json["error"]["code"]
        .as_i64()
        .unwrap_or_else(|| panic!("no error: {}", r.text))
}

// Modern (2026-07-28).

#[tokio::test]
async fn discover_answers_with_versions_and_cache_fields() {
    let (app, _, token) = app_with_token().await;
    let r = modern(&app, &token, "server/discover", json!({})).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["jsonrpc"], "2.0");
    assert_eq!(r.json["id"], 1);
    let res = &r.json["result"];
    assert_eq!(res["resultType"], "complete");
    assert_eq!(
        res["supportedVersions"],
        json!(["2026-07-28", "2025-11-25", "2025-06-18"])
    );
    assert_eq!(res["capabilities"], json!({"tools": {}}));
    assert_eq!(res["ttlMs"], 3_600_000);
    assert_eq!(res["cacheScope"], "private");
    assert_eq!(
        res["_meta"]["io.modelcontextprotocol/serverInfo"]["name"],
        "sibyl-workoutd"
    );
    assert!(res["instructions"].as_str().unwrap().contains("request_id"));
    assert!(r.headers.get("mcp-session-id").is_none());
    assert!(
        r.headers["content-type"]
            .to_str()
            .unwrap()
            .starts_with("application/json")
    );
    let r = modern(&app, &token, "tools/list", json!({})).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["result"]["resultType"], "complete");
    assert_eq!(r.json["result"]["ttlMs"], 3_600_000);
    assert!(r.json["result"]["tools"].is_array());
}

#[tokio::test]
async fn a_missing_or_different_header_is_32020() {
    let (app, _, token) = app_with_token().await;
    let body = |method: &str, params: Value| {
        let mut params = params;
        params["_meta"] = meta();
        json!({"jsonrpc": "2.0", "id": 1, "method": method, "params": params})
    };
    let cases: Vec<(Value, Vec<(&str, &str)>)> = vec![
        // No Mcp-Method.
        (
            body("tools/list", json!({})),
            vec![("mcp-protocol-version", MODERN)],
        ),
        // Another method.
        (
            body("tools/list", json!({})),
            vec![
                ("mcp-protocol-version", MODERN),
                ("mcp-method", "server/discover"),
            ],
        ),
        // No protocol header, or another one than `_meta`'s.
        (
            body("tools/list", json!({})),
            vec![("mcp-method", "tools/list")],
        ),
        (
            body("tools/list", json!({})),
            vec![
                ("mcp-protocol-version", "2025-11-25"),
                ("mcp-method", "tools/list"),
            ],
        ),
        // Mcp-Name missing or other on tools/call.
        (
            body(
                "tools/call",
                json!({"name": "list_exercises", "arguments": {}}),
            ),
            vec![
                ("mcp-protocol-version", MODERN),
                ("mcp-method", "tools/call"),
            ],
        ),
        (
            body(
                "tools/call",
                json!({"name": "list_exercises", "arguments": {}}),
            ),
            vec![
                ("mcp-protocol-version", MODERN),
                ("mcp-method", "tools/call"),
                ("mcp-name", "other"),
            ],
        ),
        // A broken sentinel.
        (
            body(
                "tools/call",
                json!({"name": "list_exercises", "arguments": {}}),
            ),
            vec![
                ("mcp-protocol-version", MODERN),
                ("mcp-method", "tools/call"),
                ("mcp-name", "=?base64?!!?="),
            ],
        ),
    ];
    for (b, headers) in cases {
        let r = post(&app, &token, b, &headers).await;
        assert_eq!(r.status, 400, "{headers:?}: {}", r.text);
        assert_eq!(rpc_code(&r), -32020, "{headers:?}");
        assert_eq!(r.json["id"], 1);
    }
}

#[tokio::test]
async fn a_base64_name_header_is_decoded() {
    let (app, _, token) = app_with_token().await;
    let mut params = json!({"name": "list_exercises", "arguments": {}});
    params["_meta"] = meta();
    let r = post(
        &app,
        &token,
        json!({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": params}),
        &[
            ("mcp-protocol-version", MODERN),
            ("mcp-method", "tools/call"),
            // "list_exercises"
            ("mcp-name", "=?base64?bGlzdF9leGVyY2lzZXM=?="),
        ],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_ne!(r.json["error"]["code"], -32020, "{}", r.text);
}

#[tokio::test]
async fn an_unknown_version_is_32022() {
    let (app, _, token) = app_with_token().await;
    let mut m = meta();
    m["io.modelcontextprotocol/protocolVersion"] = json!("2027-01-01");
    let r = post(
        &app,
        &token,
        json!({"jsonrpc": "2.0", "id": 1, "method": "tools/list", "params": {"_meta": m}}),
        &[
            ("mcp-protocol-version", "2027-01-01"),
            ("mcp-method", "tools/list"),
        ],
    )
    .await;
    assert_eq!(r.status, 400, "{}", r.text);
    assert_eq!(rpc_code(&r), -32022);
    assert_eq!(
        r.json["error"]["data"],
        json!({"supported": ["2026-07-28", "2025-11-25", "2025-06-18"], "requested": "2027-01-01"})
    );
}

#[tokio::test]
async fn an_unknown_method_is_404() {
    let (app, _, token) = app_with_token().await;
    for method in ["ping", "initialize", "resources/list", "prompts/list"] {
        let r = modern(&app, &token, method, json!({})).await;
        assert_eq!(r.status, 404, "{method}: {}", r.text);
        assert_eq!(rpc_code(&r), -32601, "{method}");
    }
}

#[tokio::test]
async fn a_missing_required_meta_key_is_400() {
    let (app, _, token) = app_with_token().await;
    let r = post(
        &app,
        &token,
        json!({"jsonrpc": "2.0", "id": 1, "method": "tools/list",
               "params": {"_meta": {"io.modelcontextprotocol/protocolVersion": MODERN}}}),
        &[
            ("mcp-protocol-version", MODERN),
            ("mcp-method", "tools/list"),
        ],
    )
    .await;
    assert_eq!(r.status, 400, "{}", r.text);
    assert_eq!(rpc_code(&r), -32602);
    assert!(
        r.json["error"]["message"]
            .as_str()
            .unwrap()
            .contains("clientCapabilities")
    );
}

// Legacy (2025-11-25, 2025-06-18).

#[tokio::test]
async fn initialize_answers_a_known_version() {
    let (app, _, token) = app_with_token().await;
    let init = |v: &str| json!({"protocolVersion": v, "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}});
    let r = legacy(&app, &token, "initialize", init("2025-06-18"), None).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let res = &r.json["result"];
    assert_eq!(r.json["id"], "a");
    assert_eq!(res["protocolVersion"], "2025-06-18");
    assert_eq!(
        res["capabilities"],
        json!({"tools": {"listChanged": false}})
    );
    assert_eq!(res["serverInfo"]["name"], "sibyl-workoutd");
    assert!(res["instructions"].is_string());
    assert!(res.get("resultType").is_none());
    assert!(r.headers.get("mcp-session-id").is_none());
    let r = legacy(&app, &token, "initialize", init("1999-01-01"), None).await;
    assert_eq!(r.json["result"]["protocolVersion"], "2025-11-25");
    let r = legacy(&app, &token, "initialize", init("2025-03-26"), None).await;
    assert_eq!(r.json["result"]["protocolVersion"], "2025-11-25");
    // Then tools/list with the header.
    let r = legacy(&app, &token, "tools/list", json!({}), Some("2025-11-25")).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert!(r.json["result"]["tools"].is_array());
}

#[tokio::test]
async fn a_legacy_call_without_the_header_is_400() {
    let (app, _, token) = app_with_token().await;
    let r = legacy(&app, &token, "tools/list", json!({}), None).await;
    assert_eq!(r.status, 400, "{}", r.text);
    assert_eq!(rpc_code(&r), -32022);
    assert_eq!(r.json["error"]["data"]["requested"], Value::Null);
    assert_eq!(r.json["error"]["data"]["supported"][0], "2026-07-28");
}

#[tokio::test]
async fn a_2025_03_26_header_is_400() {
    let (app, _, token) = app_with_token().await;
    let r = legacy(&app, &token, "tools/list", json!({}), Some("2025-03-26")).await;
    assert_eq!(r.status, 400, "{}", r.text);
    assert_eq!(rpc_code(&r), -32022);
    assert_eq!(r.json["error"]["data"]["requested"], "2025-03-26");
}

#[tokio::test]
async fn initialized_notification_is_202() {
    let (app, _, token) = app_with_token().await;
    for headers in [vec![], vec![("mcp-protocol-version", "2025-06-18")]] {
        let r = post(
            &app,
            &token,
            json!({"jsonrpc": "2.0", "method": "notifications/initialized"}),
            &headers,
        )
        .await;
        assert_eq!(r.status, 202, "{headers:?}: {}", r.text);
        assert!(r.bytes.is_empty());
    }
}

#[tokio::test]
async fn ping_is_an_empty_result() {
    let (app, _, token) = app_with_token().await;
    let r = legacy(&app, &token, "ping", json!({}), Some("2025-11-25")).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, json!({"jsonrpc": "2.0", "id": "a", "result": {}}));
}

#[tokio::test]
async fn an_unknown_legacy_method_is_200_32601() {
    let (app, _, token) = app_with_token().await;
    let r = legacy(
        &app,
        &token,
        "resources/list",
        json!({}),
        Some("2025-11-25"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(rpc_code(&r), -32601);
}

// Both eras.

#[tokio::test]
async fn only_an_mcp_token_opens_mcp() {
    let (app, cookie, token) = app_with_token().await;
    let device = app.pair_with_cookie(&cookie, "board").await;
    let (removed_id, removed) = app.mcp_token(&cookie, "old").await;
    let r = app
        .call(
            "DELETE",
            &format!("/api/v1/mcp-tokens/{removed_id}"),
            None,
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 204);
    let ping = serde_json::to_vec(&json!({"jsonrpc": "2.0", "id": 1, "method": "ping"})).unwrap();
    for auth in [
        Auth::None,
        Auth::Bearer(device),
        Auth::Cookie(cookie.clone()),
        Auth::Bearer(removed),
        Auth::Bearer("sibyl_mcp_".to_string() + &"0".repeat(64)),
    ] {
        let r = app
            .call_raw_with(
                "POST",
                "/mcp",
                "application/json",
                ping.clone(),
                &auth,
                &[("mcp-protocol-version", "2025-11-25")],
            )
            .await;
        assert_eq!(r.status, 401, "{}", r.text);
        assert_eq!(r.headers["www-authenticate"], "Bearer");
        assert_eq!(r.json["error"], "unauthorized");
    }
    // The scheme in lower case passes.
    let r = app
        .call_raw_with(
            "POST",
            "/mcp",
            "application/json",
            ping,
            &Auth::None,
            &[
                ("mcp-protocol-version", "2025-11-25"),
                ("authorization", &format!("bearer {token}")),
            ],
        )
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
}

#[tokio::test]
async fn a_token_of_a_removed_account_or_changed_password_opens_nothing() {
    let (app, owner, _) = app_with_token().await;
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            Some(json!({"username": "guest", "password": "secret2"})),
            &Auth::Cookie(owner.clone()),
        )
        .await;
    assert_eq!(r.status, 201);
    let login = |pw: &'static str| {
        let app = &app;
        async move {
            let r = app
                .call(
                    "POST",
                    "/api/v1/login",
                    Some(json!({"username": "guest", "password": pw})),
                    &Auth::None,
                )
                .await;
            assert_eq!(r.status, 200, "{}", r.text);
            common::cookie_pair(&r.headers)
        }
    };
    let guest = login("secret2").await;
    let (_, by_guest) = app.mcp_token(&guest, "guest's").await;
    assert_eq!(
        legacy(&app, &by_guest, "ping", json!({}), Some("2025-11-25"))
            .await
            .status,
        200
    );
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            Some(json!({"current_password": "secret2", "new_password": "secret3"})),
            &Auth::Cookie(guest.clone()),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(
        legacy(&app, &by_guest, "ping", json!({}), Some("2025-11-25"))
            .await
            .status,
        401
    );
    let (_, again) = app.mcp_token(&guest, "guest's 2").await;
    assert_eq!(
        legacy(&app, &again, "ping", json!({}), Some("2025-11-25"))
            .await
            .status,
        200
    );
    let r = app
        .call(
            "DELETE",
            "/api/v1/accounts/guest",
            None,
            &Auth::Cookie(owner),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    assert_eq!(
        legacy(&app, &again, "ping", json!({}), Some("2025-11-25"))
            .await
            .status,
        401
    );
}

#[tokio::test]
async fn another_origin_is_refused() {
    let (app, _, token) = app_with_token().await;
    for origin in ["https://evil.example", "http://localhost", "null"] {
        let r = post(
            &app,
            &token,
            json!({"jsonrpc": "2.0", "id": 1, "method": "ping"}),
            &[("origin", origin), ("mcp-protocol-version", "2025-11-25")],
        )
        .await;
        assert_eq!(r.status, 403, "{origin}: {}", r.text);
        assert_eq!(r.json["jsonrpc"], "2.0");
        assert!(r.json.get("id").is_none());
        assert!(r.json["error"]["code"].is_i64());
    }
    // No Origin passes.
    let r = legacy(&app, &token, "ping", json!({}), Some("2025-11-25")).await;
    assert_eq!(r.status, 200);
}

#[tokio::test]
async fn a_batch_a_null_id_no_jsonrpc_or_array_params_is_32600() {
    let (app, _, token) = app_with_token().await;
    for body in [
        json!([{"jsonrpc": "2.0", "id": 1, "method": "ping"}]),
        json!({"jsonrpc": "2.0", "id": null, "method": "ping"}),
        json!({"id": 1, "method": "ping"}),
        json!({"jsonrpc": "2.0", "id": 1, "method": "ping", "params": [1]}),
    ] {
        let r = post(
            &app,
            &token,
            body.clone(),
            &[("mcp-protocol-version", "2025-11-25")],
        )
        .await;
        assert_eq!(r.status, 400, "{body}: {}", r.text);
        assert_eq!(rpc_code(&r), -32600, "{body}");
    }
}

#[tokio::test]
async fn not_json_is_32700_with_a_null_id() {
    let (app, _, token) = app_with_token().await;
    let r = app
        .call_raw_with(
            "POST",
            "/mcp",
            "application/json",
            b"{not json".to_vec(),
            &Auth::Bearer(token),
            &[],
        )
        .await;
    assert_eq!(r.status, 400, "{}", r.text);
    assert_eq!(rpc_code(&r), -32700);
    assert_eq!(r.json["id"], Value::Null);
}

#[tokio::test]
async fn get_and_delete_are_405() {
    let (app, _, token) = app_with_token().await;
    for method in ["GET", "DELETE", "PUT"] {
        let r = app
            .call(method, "/mcp", None, &Auth::Bearer(token.clone()))
            .await;
        assert_eq!(r.status, 405, "{method}: {}", r.text);
        assert_eq!(r.json["error"], "method_not_allowed");
    }
}

#[tokio::test]
async fn mcp_replies_carry_the_server_time() {
    let (app, _, token) = app_with_token().await;
    let r = legacy(&app, &token, "ping", json!({}), Some("2025-11-25")).await;
    assert_eq!(
        r.headers["x-server-time-ms"],
        common::T0.to_string().as_str()
    );
    let r = app.call("POST", "/mcp", None, &Auth::None).await;
    assert_eq!(r.status, 401);
    assert!(r.headers.contains_key("x-server-time-ms"));
}

#[tokio::test]
async fn a_text_body_is_415_and_over_64_kib_413() {
    let (app, _, token) = app_with_token().await;
    let ping = br#"{"jsonrpc":"2.0","id":1,"method":"ping"}"#.to_vec();
    for content_type in ["text/plain", "application/x-www-form-urlencoded", ""] {
        let r = app
            .call_raw_with(
                "POST",
                "/mcp",
                content_type,
                ping.clone(),
                &Auth::Bearer(token.clone()),
                &[],
            )
            .await;
        assert_eq!(r.status, 415, "{content_type}: {}", r.text);
        assert_eq!(r.json["error"], "not_json");
    }
    let r = app
        .call_raw_with(
            "POST",
            "/mcp",
            "application/json; charset=utf-8",
            ping,
            &Auth::Bearer(token.clone()),
            &[("mcp-protocol-version", "2025-11-25")],
        )
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let big = format!(
        r#"{{"jsonrpc":"2.0","id":1,"method":"ping","params":{{"pad":"{}"}}}}"#,
        "p".repeat(65_536)
    );
    let r = app
        .call_raw_with(
            "POST",
            "/mcp",
            "application/json",
            big.into_bytes(),
            &Auth::Bearer(token),
            &[],
        )
        .await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "too_large");
}
