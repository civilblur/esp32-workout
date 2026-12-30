//! The MCP tools over `/mcp`, both eras: their list, the reads, and the writes through the records owner.

mod common;

use common::{Auth, Resp, T0, TestApp};
use serde_json::{Value, json};

const MODERN: &str = "2026-07-28";
const BENCH: &str = "5c016a58ce1d999617508ed35b900bf6";

async fn app_with_token() -> (TestApp, String, String) {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let (_, token) = app.mcp_token(&cookie, "Claude").await;
    (app, cookie, token)
}

async fn rpc(app: &TestApp, token: &str, modern: bool, method: &str, mut params: Value) -> Resp {
    let mut headers: Vec<(&str, String)> = Vec::new();
    if modern {
        params["_meta"] = json!({"io.modelcontextprotocol/protocolVersion": MODERN,
                                 "io.modelcontextprotocol/clientCapabilities": {}});
        headers.push(("mcp-protocol-version", MODERN.into()));
        headers.push(("mcp-method", method.into()));
        if let Some(n) = params["name"].as_str() {
            headers.push(("mcp-name", n.into()));
        }
    } else {
        headers.push(("mcp-protocol-version", "2025-11-25".into()));
    }
    let headers: Vec<(&str, &str)> = headers.iter().map(|(k, v)| (*k, v.as_str())).collect();
    app.call_raw_with(
        "POST",
        "/mcp",
        "application/json",
        serde_json::to_vec(&json!({"jsonrpc": "2.0", "id": 9, "method": method, "params": params}))
            .unwrap(),
        &Auth::Bearer(token.to_string()),
        &headers,
    )
    .await
}

/// A tool's result (`result` of the JSON-RPC reply), in the modern era unless `legacy`.
async fn call(app: &TestApp, token: &str, name: &str, args: Value) -> Value {
    call_in(app, token, true, name, args).await
}

async fn call_in(app: &TestApp, token: &str, modern: bool, name: &str, args: Value) -> Value {
    let r = rpc(
        app,
        token,
        modern,
        "tools/call",
        json!({"name": name, "arguments": args}),
    )
    .await;
    assert_eq!(r.status, 200, "{name}: {}", r.text);
    let result = r.json["result"].clone();
    assert!(result.is_object(), "{name}: {}", r.text);
    // The text item is the same JSON as structuredContent.
    let text = result["content"][0]["text"].as_str().unwrap();
    assert_eq!(result["content"][0]["type"], "text");
    assert_eq!(
        serde_json::from_str::<Value>(text).unwrap(),
        result["structuredContent"]
    );
    assert_eq!(result.get("resultType").is_some(), modern, "{name}");
    result
}

fn ok(result: &Value) -> &Value {
    assert_eq!(result["isError"], false, "{result}");
    &result["structuredContent"]
}

fn refused(result: &Value) -> &Value {
    assert_eq!(result["isError"], true, "{result}");
    &result["structuredContent"]
}

const NAMES: [&str; 12] = [
    "list_exercises",
    "list_routines",
    "list_sessions",
    "get_session",
    "get_settings",
    "get_stats",
    "log_set",
    "correct_set",
    "set_hidden",
    "save_exercise",
    "save_routine",
    "save_rotation",
];

#[tokio::test]
async fn tools_list_names_the_twelve_tools_in_order() {
    let (app, _, token) = app_with_token().await;
    for modern in [true, false] {
        let r = rpc(&app, &token, modern, "tools/list", json!({})).await;
        assert_eq!(r.status, 200, "{}", r.text);
        let tools = r.json["result"]["tools"].as_array().unwrap();
        let names: Vec<&str> = tools.iter().map(|t| t["name"].as_str().unwrap()).collect();
        assert_eq!(names, NAMES);
        for (i, t) in tools.iter().enumerate() {
            assert_eq!(t["inputSchema"]["type"], "object", "{}", t["name"]);
            assert_eq!(
                t["inputSchema"]["additionalProperties"], false,
                "{}",
                t["name"]
            );
            assert!(t["title"].is_string() && t["description"].is_string());
            let a = &t["annotations"];
            if i < 6 {
                assert_eq!(a, &json!({"readOnlyHint": true}), "{}", t["name"]);
            } else {
                // Only set_hidden and save_rotation come to the same state from the same arguments every time.
                let idempotent = matches!(t["name"].as_str(), Some("set_hidden" | "save_rotation"));
                assert_eq!(
                    a,
                    &json!({"readOnlyHint": false, "destructiveHint": false, "idempotentHint": idempotent}),
                    "{}",
                    t["name"]
                );
            }
        }
    }
}

#[tokio::test]
async fn each_read_tool_answers() {
    let (app, cookie, token) = app_with_token().await;
    let ex = call(&app, &token, "list_exercises", json!({})).await;
    let list = ok(&ex)["exercises"].as_array().unwrap().clone();
    assert_eq!(list.len(), 15);
    let bench = list.iter().find(|e| e["id"] == BENCH).unwrap();
    assert_eq!(bench["name"], "Bench press");
    assert_eq!(
        bench["change_no"],
        app.state
            .slices
            .records
            .get(BENCH)
            .unwrap()
            .unwrap()
            .change_no
    );
    let r = call(
        &app,
        &token,
        "list_routines",
        json!({"include_hidden": true}),
    )
    .await;
    let names: Vec<&str> = ok(&r)["routines"]
        .as_array()
        .unwrap()
        .iter()
        .map(|r| r["name"].as_str().unwrap())
        .collect();
    assert_eq!(names, ["Routine A", "Routine B"]);
    assert_eq!(
        ok(&r)["rotation"]["routine_ids"].as_array().unwrap().len(),
        2
    );
    assert!(ok(&r)["routines"][0]["items"][0]["exercise_name"].is_string());
    assert_eq!(ok(&r)["routines"][0]["type"], "full_body");
    let s = call(&app, &token, "get_settings", json!({})).await;
    assert_eq!(ok(&s)["settings"]["session_gap_min"], 120);
    let r = call_in(&app, &token, false, "list_sessions", json!({"limit": 5})).await;
    assert_eq!(ok(&r)["sessions"], json!([]));
    // get_stats answers as the route does.
    for (view, path) in [
        ("training_days", "/api/v1/stats/training-days?range=4w"),
        ("muscle_groups", "/api/v1/stats/muscle-groups?range=4w"),
        ("exercises", "/api/v1/stats/exercises?range=4w"),
    ] {
        let r = call(
            &app,
            &token,
            "get_stats",
            json!({"view": view, "range": "4w"}),
        )
        .await;
        let route = app
            .call("GET", path, None, &Auth::Cookie(cookie.clone()))
            .await;
        assert_eq!(route.status, 200);
        assert_eq!(ok(&r), &route.json, "{view}");
    }
    let r = call(
        &app,
        &token,
        "get_stats",
        json!({"view": "exercise", "exercise_id": BENCH}),
    )
    .await;
    let route = app
        .call(
            "GET",
            &format!("/api/v1/stats/exercises/{BENCH}"),
            None,
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(ok(&r), &route.json);
    for (args, code) in [
        (json!({"view": "training_days", "range": "2w"}), "bad_range"),
        (
            json!({"view": "training_days", "today": "soon"}),
            "bad_today",
        ),
        (
            json!({"view": "exercise", "exercise_id": "f".repeat(32)}),
            "not_found",
        ),
        (json!({"view": "nope"}), "bad_arguments"),
    ] {
        let r = call(&app, &token, "get_stats", args).await;
        assert_eq!(refused(&r)["error"], code);
    }
}

fn log_args(request_id: &str, reps: i64) -> Value {
    json!({"request_id": request_id, "exercise_id": BENCH, "weight_g": 60_000, "reps": reps,
           "day": "2026-12-24"})
}

#[tokio::test]
async fn log_set_through_mcp_reaches_a_device_pull() {
    let (app, cookie, token) = app_with_token().await;
    let device = app.pair_with_cookie(&cookie, "board").await;
    let r = call_in(
        &app,
        &token,
        false,
        "log_set",
        log_args("2026-12-24-bench-1", 8),
    )
    .await;
    let logged = ok(&r).clone();
    assert_eq!(logged["started_session"], true);
    assert_eq!(logged["set_no"], 1);
    let pull = app
        .call(
            "GET",
            "/api/v1/changes?since=0&limit=500",
            None,
            &Auth::Bearer(device),
        )
        .await;
    assert_eq!(pull.status, 200, "{}", pull.text);
    let writer = app.state.slices.db.server_writer().unwrap();
    let records = pull.json["records"].as_array().unwrap();
    for id in [&logged["session_id"], &logged["set_id"]] {
        let rec = records.iter().find(|r| &r["id"] == id).expect("pulled");
        assert_eq!(rec["writer"], writer.as_str());
        assert_eq!(rec["changed_at_ms"], T0);
    }
    let set = records
        .iter()
        .find(|r| r["id"] == logged["set_id"])
        .unwrap();
    assert_eq!(set["data"]["weight_g"], 60_000);
    assert_eq!(set["data"]["session_id"], logged["session_id"]);
    // And get_session shows it.
    let r = call(
        &app,
        &token,
        "get_session",
        json!({"session_id": logged["session_id"]}),
    )
    .await;
    assert_eq!(ok(&r)["sets"][0]["exercise_name"], "Bench press");
    assert_eq!(ok(&r)["session"]["running"], true);
}

#[tokio::test]
async fn a_retried_log_set_over_mcp_is_one_set() {
    let (app, cookie, token) = app_with_token().await;
    let before = app.state.slices.records.count().unwrap();
    let first = call(&app, &token, "log_set", log_args("bench-1", 8)).await;
    let again = call(&app, &token, "log_set", log_args("bench-1", 8)).await;
    assert_eq!(ok(&again)["repeated"], true);
    assert_eq!(ok(&again)["set_id"], ok(&first)["set_id"]);
    assert_eq!(app.state.slices.records.count().unwrap(), before + 2);
    let other = call(&app, &token, "log_set", log_args("bench-1", 6)).await;
    assert_eq!(refused(&other)["error"], "request_id_used");
    // Another token's same request id is another set.
    let (_, second) = app.mcp_token(&cookie, "Other").await;
    let theirs = call(&app, &second, "log_set", log_args("bench-1", 8)).await;
    assert_eq!(ok(&theirs)["repeated"], false);
    assert_ne!(ok(&theirs)["set_id"], ok(&first)["set_id"]);
}

#[tokio::test]
async fn stale_is_a_tool_error() {
    let (app, _, token) = app_with_token().await;
    let r = call(
        &app,
        &token,
        "set_hidden",
        json!({"kind": "exercise", "id": BENCH, "hidden": true, "base_change_no": 1}),
    )
    .await;
    let e = refused(&r);
    assert_eq!(e["error"], "stale");
    assert!(e["detail"].as_str().unwrap().contains("read it again"));
    assert!(
        !app.state
            .slices
            .records
            .get(BENCH)
            .unwrap()
            .unwrap()
            .record
            .hidden
    );
}

#[tokio::test]
async fn bad_text_names_its_field() {
    let (app, _, token) = app_with_token().await;
    let r = call(
        &app,
        &token,
        "save_exercise",
        json!({"request_id": "x", "base_change_no": 0, "name": "Bench\u{0000}", "primary": "chest",
               "equipment": "barbell"}),
    )
    .await;
    assert_eq!(
        refused(&r),
        &json!({"error": "bad_text", "detail": "name holds a control character", "field": "name"})
    );
}

#[tokio::test]
async fn unknown_argument_fields_are_a_tool_error() {
    let (app, _, token) = app_with_token().await;
    let before = app.state.slices.records.count().unwrap();
    let mut args = log_args("x", 8);
    args["colour"] = json!("red");
    let r = call(&app, &token, "log_set", args).await;
    let e = refused(&r);
    assert_eq!(e["error"], "bad_arguments");
    assert!(e["detail"].as_str().unwrap().contains("colour"), "{e}");
    let r = call(
        &app,
        &token,
        "list_exercises",
        json!({"include_hidden": "yes"}),
    )
    .await;
    assert_eq!(refused(&r)["error"], "bad_arguments");
    assert_eq!(app.state.slices.records.count().unwrap(), before);
}

#[tokio::test]
async fn an_unknown_tool_is_32602() {
    let (app, _, token) = app_with_token().await;
    for modern in [true, false] {
        let r = rpc(
            &app,
            &token,
            modern,
            "tools/call",
            json!({"name": "drop_tables", "arguments": {}}),
        )
        .await;
        assert_eq!(r.status, 200, "{}", r.text);
        assert_eq!(r.json["error"]["code"], -32602);
    }
}

#[tokio::test]
async fn no_tool_touches_accounts_devices_home_assistant_or_tokens() {
    let (app, _, token) = app_with_token().await;
    let r = rpc(&app, &token, true, "tools/list", json!({})).await;
    for t in r.json["result"]["tools"].as_array().unwrap() {
        let text = format!("{} {}", t["name"], t["inputSchema"]).to_lowercase();
        for word in [
            "account", "password", "device", "pair", "token", "login", "ha_", "media", "trigger",
        ] {
            assert!(!text.contains(word), "{} names {word}", t["name"]);
        }
    }
}

#[tokio::test]
async fn the_writes_work_over_both_eras() {
    let (app, _, token) = app_with_token().await;
    let made = call_in(
        &app,
        &token,
        false,
        "save_exercise",
        json!({"request_id": "fly", "base_change_no": 0, "name": "Cable fly", "primary": "chest",
               "equipment": "machine"}),
    )
    .await;
    let id = ok(&made)["id"].clone();
    let r = call(
        &app,
        &token,
        "save_exercise",
        json!({"id": id, "base_change_no": ok(&made)["change_no"], "sets": 4}),
    )
    .await;
    assert_eq!(ok(&r)["repeated"], false);
    let routines = call(&app, &token, "list_routines", json!({})).await;
    let ids: Vec<Value> = ok(&routines)["routines"]
        .as_array()
        .unwrap()
        .iter()
        .map(|r| r["id"].clone())
        .collect();
    let rotation = ok(&routines)["rotation"].clone();
    let r = call(
        &app,
        &token,
        "save_rotation",
        json!({"routine_ids": [ids[1], ids[0]], "base_change_no": rotation["change_no"]}),
    )
    .await;
    assert_eq!(ok(&r)["id"], rotation["id"]);
    let r = call(
        &app,
        &token,
        "save_routine",
        json!({"request_id": "r-c", "base_change_no": 0, "name": "Routine C",
               "items": [{"exercise_id": id}]}),
    )
    .await;
    assert_eq!(ok(&r)["repeated"], false);
    let logged = call(&app, &token, "log_set", log_args("s-1", 8)).await;
    let fixed = call(
        &app,
        &token,
        "correct_set",
        json!({"request_id": "fix-1", "set_id": ok(&logged)["set_id"],
               "base_change_no": ok(&logged)["change_no"], "weight_g": 62_500, "reps": 8}),
    )
    .await;
    assert_eq!(ok(&fixed)["hidden_set_id"], ok(&logged)["set_id"]);
}
