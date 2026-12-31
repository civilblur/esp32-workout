mod common;
use common::*;
use serde_json::{Value, json};
use workoutd::protocol::PushRequest;

async fn push(app: &TestApp, token: &str, req: &PushRequest) -> Resp {
    app.call(
        "POST",
        "/api/v1/sync",
        Some(serde_json::to_value(req).unwrap()),
        &Auth::Bearer(token.to_string()),
    )
    .await
}

async fn pull(app: &TestApp, auth: &Auth, since: i64, exclude: Option<&str>) -> Resp {
    let mut path = format!("/api/v1/changes?since={since}");
    if let Some(w) = exclude {
        path.push_str(&format!("&exclude_writer={w}"));
    }
    app.call("GET", &path, None, auth).await
}

fn max_no(app: &TestApp) -> i64 {
    app.state.slices.records.max_change_no().unwrap()
}

fn fixture_push() -> PushRequest {
    serde_json::from_value(fixture("push-request.json")).unwrap()
}

#[tokio::test]
async fn push_needs_a_device_token() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let req = fixture_push();
    let r = app
        .call(
            "POST",
            "/api/v1/sync",
            Some(serde_json::to_value(&req).unwrap()),
            &Auth::None,
        )
        .await;
    assert_eq!(r.status, 401);
    assert_eq!(push(&app, "", &req).await.status, 401);
    let r = app
        .call(
            "POST",
            "/api/v1/sync",
            Some(serde_json::to_value(&req).unwrap()),
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 401);
    let r = app
        .call(
            "GET",
            "/api/v1/devices",
            None,
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    let id = r.json["devices"][0]["id"].as_i64().unwrap();
    let r = app
        .call(
            "DELETE",
            &format!("/api/v1/devices/{id}"),
            None,
            &Auth::Cookie(cookie),
        )
        .await;
    assert_eq!(r.status, 204);
    assert_eq!(push(&app, &token, &req).await.status, 401);
    assert_eq!(max_no(&app), 23);
}

#[tokio::test]
async fn server_writer_is_reserved() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let sw = app.state.slices.db.server_writer().unwrap();
    let r = push(
        &app,
        &token,
        &batch(&sw, vec![rec("set", &hex_id(1), T0, &sw, 1, json!({}))]),
    )
    .await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["error"], "bad_writer");
    assert!(r.json.get("index").is_none());
    assert_eq!(max_no(&app), 23);
}

#[tokio::test]
async fn push_fixture_then_pull_it_back() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    // The fixtures' database id.
    let db = fixture("push-response.json")["db_id"]
        .as_str()
        .unwrap()
        .to_string();
    workoutd::slices::db::seams::meta_set(&app.state.slices.db, "db_id", &db).unwrap();
    let r = push(&app, &token, &fixture_push()).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, fixture("push-response.json"));
    let r = pull(&app, &Auth::Bearer(token), 23, None).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json, fixture("changes-response.json"));
}

#[tokio::test]
async fn sync_and_changes_replies_carry_the_db_id() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let r = push(&app, &token, &fixture_push()).await;
    assert_eq!(r.status, 200);
    let db = r.json["db_id"].as_str().unwrap().to_string();
    assert_eq!(db.len(), 32);
    assert!(
        db.chars()
            .all(|c| c.is_ascii_digit() || ('a'..='f').contains(&c))
    );
    let p = pull(&app, &Auth::Bearer(token), 0, None).await;
    assert_eq!(p.json["db_id"], db.as_str());
}

#[tokio::test]
async fn resent_batch_after_lost_ack_changes_nothing() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let req = fixture_push();
    let r = push(&app, &token, &req).await;
    assert_eq!(
        (r.json["acked_seq"].as_i64(), r.json["stored"].as_i64()),
        (Some(3), Some(3))
    );
    let m = max_no(&app);
    let n = app.state.slices.records.count().unwrap();
    let r = push(&app, &token, &req).await;
    assert_eq!(r.status, 200);
    assert_eq!(r.json["acked_seq"], 3);
    assert_eq!(r.json["stored"], 0);
    assert_eq!(r.json["kept"], 3);
    assert_eq!(max_no(&app), m);
    assert_eq!(app.state.slices.records.count().unwrap(), n);
    let r = pull(&app, &Auth::Bearer(token), m, None).await;
    assert_eq!(r.json["records"].as_array().unwrap().len(), 0);
}

#[tokio::test]
async fn future_dated_record_is_stored_and_flagged() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let ta = app.pair_with_cookie(&cookie, "a").await;
    let tb = app.pair_with_cookie(&cookie, "b").await;
    let year = 365 * 86_400_000;
    let x = hex_id(7);
    let mut req = batch(
        W_A,
        vec![rec("set", &x, T0 + year, W_A, 1, json!({"v": "a"}))],
    );
    req.sent_at_ms = T0 + year;
    let r = push(&app, &ta, &req).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["future"], 1);
    assert_eq!(r.json["server_time_ms"], T0);
    let got = app.state.slices.records.get(&x).unwrap().unwrap();
    assert_eq!(got.record.changed_at_ms, T0 + year);
    let r = push(
        &app,
        &tb,
        &batch(W_B, vec![rec("set", &x, T0, W_B, 1, json!({"v": "b"}))]),
    )
    .await;
    assert_eq!(r.json["kept"], 1);
    // Exact beats approximate at the same time, even from a higher writer.
    let y = hex_id(8);
    push(
        &app,
        &ta,
        &batch(W_A, vec![rec("set", &y, T0 + 1000, W_A, 2, json!({}))]),
    )
    .await;
    let mut approx = rec("set", &y, T0 + 1000, W_B, 2, json!({"v": "approx"}));
    approx.approx = true;
    let r = push(&app, &tb, &batch(W_B, vec![approx])).await;
    assert_eq!(r.json["kept"], 1);
}

#[tokio::test]
async fn two_devices_converge_whatever_the_order() {
    let x = hex_id(9);
    let va = rec("set", &x, T0 + 1000, W_A, 1, json!({"v": "a"}));
    let vb = rec("set", &x, T0 + 2000, W_B, 1, json!({"v": "b"}));
    let mut apps = Vec::new();
    for _ in 0..2 {
        let app = TestApp::new();
        let cookie = app.account_cookie().await;
        let ta = app.pair_with_cookie(&cookie, "a").await;
        let tb = app.pair_with_cookie(&cookie, "b").await;
        apps.push((app, ta, tb));
    }
    let (a1, ta1, tb1) = &apps[0];
    assert_eq!(
        push(a1, ta1, &batch(W_A, vec![va.clone()])).await.json["stored"],
        1
    );
    assert_eq!(
        push(a1, tb1, &batch(W_B, vec![vb.clone()])).await.json["stored"],
        1
    );
    let (a2, ta2, tb2) = &apps[1];
    assert_eq!(
        push(a2, tb2, &batch(W_B, vec![vb.clone()])).await.json["stored"],
        1
    );
    let r = push(a2, ta2, &batch(W_A, vec![va.clone()])).await;
    assert_eq!(r.json["kept"], 1);
    for (app, _, _) in &apps {
        let got = app.state.slices.records.get(&x).unwrap().unwrap();
        assert_eq!(got.record.writer, W_B);
        assert_eq!(got.record.data, json!({"v": "b"}));
    }
    let r = pull(a1, &Auth::Bearer(ta1.clone()), 23, Some(W_A)).await;
    let recs = r.json["records"].as_array().unwrap();
    assert_eq!(recs.len(), 1);
    assert_eq!(recs[0]["data"], json!({"v": "b"}));
    let r = pull(a1, &Auth::Bearer(tb1.clone()), 23, Some(W_B)).await;
    assert_eq!(r.json["records"].as_array().unwrap().len(), 0);
}

#[tokio::test]
async fn oversized_or_broken_batch_stores_nothing() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let mk = |n: u32, f: &dyn Fn(u32) -> Value| {
        batch(
            W_DEV,
            (0..n)
                .map(|i| rec("set", &hex_id(1000 + i), T0, W_DEV, i as i64 + 1, f(i)))
                .collect(),
        )
    };
    let r = push(&app, &token, &mk(101, &|_| json!({}))).await;
    assert_eq!(r.status, 413);
    assert_eq!(r.json["error"], "batch_too_large");
    let note = "x".repeat(12_000);
    let r = push(&app, &token, &mk(100, &|_| json!({"note": note}))).await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "batch_too_large");
    let mut broken = mk(100, &|_| json!({}));
    broken.records[57].id = "nope".into();
    let r = push(&app, &token, &broken).await;
    assert_eq!(r.status, 422);
    assert_eq!(r.json, fixture("error-invalid-record.json"));
    assert_eq!(max_no(&app), 23);
    let r = push(&app, &token, &mk(100, &|_| json!({}))).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["acked_seq"], 100);
    assert_eq!(r.json["stored"], 100);
}

#[tokio::test]
async fn malformed_json_is_bad_json_without_index() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let r = app
        .call_raw(
            "POST",
            "/api/v1/sync",
            "application/json",
            b"{nope".to_vec(),
            &Auth::Bearer(token.clone()),
        )
        .await;
    assert_eq!(r.status, 400);
    assert_eq!(r.json["error"], "bad_json");
    let r = app
        .call(
            "POST",
            "/api/v1/sync",
            Some(json!({"writer": W_DEV})),
            &Auth::Bearer(token),
        )
        .await;
    assert_eq!(r.status, 422);
    assert_eq!(r.json["error"], "bad_json");
    assert!(r.json.get("index").is_none());
}

#[tokio::test]
async fn pull_query_is_checked() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let dev = Auth::Bearer(token);
    let check = |path: &'static str, status: u16, code: &'static str| {
        let (app, dev) = (&app, &dev);
        async move {
            let r = app.call("GET", path, None, dev).await;
            assert_eq!(
                (r.status, r.json["error"].as_str()),
                (status, Some(code)),
                "{path}"
            );
        }
    };
    check("/api/v1/changes?limit=abc", 400, "bad_query").await;
    check("/api/v1/changes?limit=0", 400, "bad_limit").await;
    check("/api/v1/changes?limit=501", 400, "bad_limit").await;
    check("/api/v1/changes?since=-1", 400, "bad_since").await;
    check("/api/v1/changes?exclude_writer=xyz", 400, "bad_writer").await;
    let r = app
        .call("GET", "/api/v1/changes?limit=500", None, &dev)
        .await;
    assert_eq!(r.status, 200);
    assert_eq!(r.json["records"].as_array().unwrap().len(), 23);
    let r = app.call("GET", "/api/v1/changes", None, &Auth::None).await;
    assert_eq!(r.status, 401);
    assert_eq!(r.json["error"], "unauthorized");
    let r = app
        .call("GET", "/api/v1/changes", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(r.status, 200);
}

#[tokio::test]
async fn ha_options_keep_the_latest() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (web, dev) = (Auth::Cookie(cookie), Auth::Bearer(token));
    let r = app.call("GET", "/api/v1/ha-options", None, &web).await;
    assert_eq!(r.json, json!({"options": null, "updated_at_ms": null}));
    let r = app
        .call(
            "PUT",
            "/api/v1/ha-options",
            Some(fixture("ha-options.json")),
            &dev,
        )
        .await;
    assert_eq!(r.status, 204);
    app.clock.advance(1000);
    let r = app
        .call(
            "PUT",
            "/api/v1/ha-options",
            Some(json!({"media_players": []})),
            &dev,
        )
        .await;
    assert_eq!(r.status, 204);
    let r = app.call("GET", "/api/v1/ha-options", None, &web).await;
    assert_eq!(
        r.json,
        json!({"options": {"media_players": []}, "updated_at_ms": T0 + 1000})
    );
    let r = app
        .call("PUT", "/api/v1/ha-options", Some(json!([1, 2])), &dev)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (422, Some("bad_options"))
    );
    let r = app
        .call("PUT", "/api/v1/ha-options", Some(json!({})), &web)
        .await;
    assert_eq!(r.status, 401);
    let big = json!({"x": "y".repeat(300 * 1024)});
    let r = app.call("PUT", "/api/v1/ha-options", Some(big), &dev).await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (413, Some("too_large"))
    );
    let r = app.call("GET", "/api/v1/ha-options", None, &dev).await;
    assert_eq!(r.status, 200);
    let r = app
        .call("GET", "/api/v1/ha-options", None, &Auth::None)
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (401, Some("unauthorized"))
    );
}

#[tokio::test]
async fn unparsable_ha_options_is_a_500() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    workoutd::slices::home_assistant::seams::put_options_body_now(
        &app.state.slices.ha,
        "{not json",
        T0,
    )
    .unwrap();
    let r = app
        .call("GET", "/api/v1/ha-options", None, &Auth::Cookie(cookie))
        .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (500, Some("internal"))
    );
}

#[tokio::test]
async fn push_reply_carries_the_newest_change_no() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let r = push(&app, &token, &fixture_push()).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["change_no"], max_no(&app));
    // Sent again: nothing stored, the newest number all the same.
    let r = push(&app, &token, &fixture_push()).await;
    assert_eq!(r.json["change_no"], max_no(&app));
}
