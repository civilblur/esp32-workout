//! Web writes: `POST /api/v1/records` (W6, Review Focus 1, 2 and 5).

mod common;
use common::*;
use serde_json::{Value, json};
use workoutd::protocol::{MAX_DATA_DEPTH, WebWriteRequest, data_depth};
use workoutd::store::{self, records};

/// The seed's Bench press (`sibyl-seed/exercise/bench-press`).
const BENCH: &str = "5c016a58ce1d999617508ed35b900bf6";

fn wr(id: &str, kind: &str, data: Value, base: i64) -> Value {
    json!({"id": id, "kind": kind, "hidden": false, "data": data, "base_change_no": base})
}

async fn write(app: &TestApp, cookie: &str, records: Vec<Value>) -> Resp {
    app.call(
        "POST",
        "/api/v1/records",
        Some(json!({ "records": records })),
        &Auth::Cookie(cookie.to_string()),
    )
    .await
}

async fn pull(app: &TestApp, auth: &Auth, since: i64, exclude: Option<&str>) -> Resp {
    let mut path = format!("/api/v1/changes?since={since}&limit=500");
    if let Some(w) = exclude {
        path.push_str(&format!("&exclude_writer={w}"));
    }
    app.call("GET", &path, None, auth).await
}

async fn push(app: &TestApp, token: &str, req: &workoutd::protocol::PushRequest) -> Resp {
    app.call(
        "POST",
        "/api/v1/sync",
        Some(serde_json::to_value(req).unwrap()),
        &Auth::Bearer(token.to_string()),
    )
    .await
}

fn stored(app: &TestApp, id: &str) -> workoutd::protocol::PulledRecord {
    records::get(&app.state.store.lock(), id)
        .unwrap()
        .expect("record is stored")
}

fn max_no(app: &TestApp) -> i64 {
    records::max_change_no(&app.state.store.lock()).unwrap()
}

fn count(app: &TestApp) -> i64 {
    records::count(&app.state.store.lock()).unwrap()
}

fn server_writer(app: &TestApp) -> String {
    store::server_writer(&app.state.store.lock()).unwrap()
}

/// The seed Bench press's data with another name.
fn bench_named(app: &TestApp, name: &str) -> Value {
    let mut d = stored(app, BENCH).record.data;
    d["name"] = json!(name);
    d
}

/// The current version of `id` in a full pull.
async fn pulled(app: &TestApp, cookie: &str, id: &str) -> Value {
    let r = pull(app, &Auth::Cookie(cookie.to_string()), 0, None).await;
    assert_eq!(r.status, 200, "{}", r.text);
    r.json["records"]
        .as_array()
        .unwrap()
        .iter()
        .find(|x| x["id"] == id)
        .cloned()
        .expect("record in the pull")
}

#[tokio::test]
async fn web_write_needs_a_web_session() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let body = json!({"records": [wr(&hex_id(900), "exercise", json!({"name": "X"}), 0)]});
    for auth in [Auth::None, Auth::Bearer(token)] {
        let r = app
            .call("POST", "/api/v1/records", Some(body.clone()), &auth)
            .await;
        assert_eq!(r.status, 401, "{}", r.text);
        assert_eq!(r.json["error"], "unauthorized");
    }
    assert_eq!(max_no(&app), 22);
}

#[tokio::test]
async fn new_record_is_stored_with_the_server_writer() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let before = max_no(&app);
    let id = hex_id(900);
    let r = write(
        &app,
        &cookie,
        vec![wr(&id, "exercise", json!({"name": "Farmer's walk"}), 0)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let got = &r.json["records"][0];
    assert_eq!(got["id"], id.as_str());
    assert_eq!(got["kind"], "exercise");
    assert_eq!(got["writer"], server_writer(&app).as_str());
    assert_eq!(got["changed_at_ms"], T0);
    assert_eq!(got["approx"], false);
    assert_eq!(got["hidden"], false);
    assert_eq!(got["data"], json!({"name": "Farmer's walk"}));
    assert!(got.get("seq").is_none(), "{got}");
    assert_eq!(got["change_no"], before + 1);
    assert_eq!(r.json["records"].as_array().unwrap().len(), 1);

    let p = pull(&app, &Auth::Cookie(cookie.clone()), before, None).await;
    assert_eq!(p.status, 200, "{}", p.text);
    assert_eq!(r.json["db_id"], p.json["db_id"]);
    assert_eq!(p.json["records"].as_array().unwrap().len(), 1);
    assert_eq!(&p.json["records"][0], got);
}

#[tokio::test]
async fn edit_of_a_seed_record_wins_and_keeps_its_id() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let base = stored(&app, BENCH).change_no;
    let data = bench_named(&app, "Bench press (flat)");
    let r = write(
        &app,
        &cookie,
        vec![wr(BENCH, "exercise", data.clone(), base)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let got = &r.json["records"][0];
    assert_eq!(got["id"], BENCH);
    assert_eq!(got["changed_at_ms"], T0);
    assert_eq!(got["data"], data);
    let now = stored(&app, BENCH);
    assert_eq!(now.record.data["name"], "Bench press (flat)");
    assert_eq!(now.record.writer, server_writer(&app));
    assert_eq!(now.change_no, 23);
    assert_eq!(count(&app), 22);
}

#[tokio::test]
async fn web_edit_beats_a_future_dated_version() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let id = hex_id(901);
    let ahead = T0 + 86_400_000;
    let dev = rec("exercise", &id, ahead, W_DEV, 1, json!({"name": "Device"}));
    let r = push(&app, &token, &batch(W_DEV, vec![dev])).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["stored"], 1);
    let base = stored(&app, &id).change_no;

    let r = write(
        &app,
        &cookie,
        vec![wr(&id, "exercise", json!({"name": "Web"}), base)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["records"][0]["changed_at_ms"], ahead + 1);
    assert_eq!(r.json["records"][0]["data"], json!({"name": "Web"}));
    let now = stored(&app, &id);
    assert_eq!(now.record.changed_at_ms, ahead + 1);
    assert_eq!(now.record.data, json!({"name": "Web"}));
    assert_eq!(now.record.writer, server_writer(&app));
}

#[tokio::test]
async fn offline_device_edit_older_than_the_web_edit_loses() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let base = stored(&app, BENCH).change_no;
    let web = bench_named(&app, "Bench press (web)");
    let r = write(
        &app,
        &cookie,
        vec![wr(BENCH, "exercise", web.clone(), base)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);

    let dev = rec(
        "exercise",
        BENCH,
        T0 - 60_000,
        W_DEV,
        1,
        bench_named(&app, "Bench press (device)"),
    );
    let r = push(&app, &token, &batch(W_DEV, vec![dev])).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["kept"], 1);
    assert_eq!(r.json["stored"], 0);

    let p = pulled(&app, &cookie, BENCH).await;
    assert_eq!(p["data"], web);
    assert_eq!(p["writer"], server_writer(&app).as_str());
}

#[tokio::test]
async fn later_device_edit_beats_the_web_edit() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let base = stored(&app, BENCH).change_no;
    let web = bench_named(&app, "Bench press (web)");
    let r = write(&app, &cookie, vec![wr(BENCH, "exercise", web, base)]).await;
    assert_eq!(r.status, 200, "{}", r.text);

    let device = bench_named(&app, "Bench press (device)");
    let dev = rec("exercise", BENCH, T0 + 1_000, W_DEV, 1, device.clone());
    let r = push(&app, &token, &batch(W_DEV, vec![dev])).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["stored"], 1);

    let p = pulled(&app, &cookie, BENCH).await;
    assert_eq!(p["data"], device);
    assert_eq!(p["writer"], W_DEV);
}

#[tokio::test]
async fn web_write_needs_json() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let before = count(&app);
    let body = json!({"records": [wr(&hex_id(900), "exercise", json!({"name": "X"}), 0)]});
    for ct in ["text/plain", "application/x-www-form-urlencoded", ""] {
        let r = app
            .call_raw(
                "POST",
                "/api/v1/records",
                ct,
                serde_json::to_vec(&body).unwrap(),
                &Auth::Cookie(cookie.clone()),
            )
            .await;
        assert_eq!(r.status, 415, "{ct}: {}", r.text);
        assert_eq!(r.json["error"], "not_json");
    }
    assert_eq!(count(&app), before);
    assert_eq!(max_no(&app), 22);
}

#[tokio::test]
async fn stale_base_is_refused_whole() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let before = count(&app);
    let b = stored(&app, BENCH);
    let r = write(
        &app,
        &cookie,
        vec![
            wr(&hex_id(902), "exercise", json!({"name": "A"}), 0),
            wr(BENCH, "exercise", bench_named(&app, "B"), b.change_no - 1),
        ],
    )
    .await;
    assert_eq!(r.status, 409, "{}", r.text);
    assert_eq!(r.json["error"], "stale");
    assert_eq!(r.json["detail"], "the record changed since it was read");
    assert_eq!(r.json["index"], 1);
    assert_eq!(count(&app), before);
    assert_eq!(max_no(&app), 22);
    assert_eq!(stored(&app, BENCH), b);
}

#[tokio::test]
async fn existing_record_with_base_zero_is_stale() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = write(
        &app,
        &cookie,
        vec![wr(BENCH, "exercise", bench_named(&app, "B"), 0)],
    )
    .await;
    assert_eq!(r.status, 409, "{}", r.text);
    assert_eq!(r.json["error"], "stale");
    assert_eq!(r.json["index"], 0);
    assert_eq!(max_no(&app), 22);
}

#[tokio::test]
async fn new_record_with_a_base_is_stale() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let r = write(
        &app,
        &cookie,
        vec![wr(&hex_id(903), "exercise", json!({"name": "X"}), 5)],
    )
    .await;
    assert_eq!(r.status, 409, "{}", r.text);
    assert_eq!(r.json["index"], 0);
    assert_eq!(count(&app), 22);
}

#[tokio::test]
async fn kind_cannot_change() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let base = stored(&app, BENCH).change_no;
    let r = write(
        &app,
        &cookie,
        vec![wr(BENCH, "routine", json!({"name": "R"}), base)],
    )
    .await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["error"], "invalid_record");
    assert_eq!(r.json["detail"], "kind_mismatch");
    assert_eq!(r.json["index"], 0);
    assert_eq!(max_no(&app), 22);
    assert_eq!(stored(&app, BENCH).record.kind, "exercise");
}

#[tokio::test]
async fn bad_writes_are_refused_with_their_index() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let good = || wr(&hex_id(904), "exercise", json!({"name": "Good"}), 0);
    let mut deep = json!({});
    for _ in 0..MAX_DATA_DEPTH {
        deep = json!({ "a": deep });
    }
    assert_eq!(data_depth(&deep), MAX_DATA_DEPTH + 1);
    let cases: Vec<(&str, Value)> = vec![
        ("bad_id", wr("XYZ", "exercise", json!({}), 0)),
        ("bad_kind", wr(&hex_id(905), "Set", json!({}), 0)),
        ("bad_data", wr(&hex_id(905), "exercise", json!([]), 0)),
        (
            "data_too_large",
            wr(
                &hex_id(905),
                "exercise",
                json!({ "s": "x".repeat(16_385) }),
                0,
            ),
        ),
        ("data_too_deep", wr(&hex_id(905), "exercise", deep, 0)),
        ("bad_base", wr(&hex_id(905), "exercise", json!({}), -1)),
        ("duplicate_id", good()),
    ];
    for (code, bad) in cases {
        let r = write(&app, &cookie, vec![good(), bad]).await;
        assert_eq!(r.status, 422, "{code}: {}", r.text);
        assert_eq!(r.json["error"], "invalid_record", "{code}");
        assert_eq!(r.json["detail"], code);
        assert_eq!(r.json["index"], 1, "{code}");
        assert_eq!(count(&app), 22, "{code}");
    }

    let r = write(&app, &cookie, vec![]).await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["error"], "empty_batch");

    let many: Vec<Value> = (0..101)
        .map(|n| wr(&hex_id(1000 + n), "exercise", json!({}), 0))
        .collect();
    let r = write(&app, &cookie, many).await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "batch_too_large");

    // A body over 1 MiB, though every record is within its own limits.
    let big: Vec<Value> = (0..70)
        .map(|n| {
            wr(
                &hex_id(2000 + n),
                "exercise",
                json!({"s": "x".repeat(15_000)}),
                0,
            )
        })
        .collect();
    let r = write(&app, &cookie, big).await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "batch_too_large");

    // The wrong shape (no base_change_no) is the usual bad_json.
    let r = write(
        &app,
        &cookie,
        vec![json!({"id": hex_id(906), "kind": "exercise", "hidden": false, "data": {}})],
    )
    .await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["error"], "bad_json");

    assert_eq!(count(&app), 22);
    assert_eq!(max_no(&app), 22);
}

#[tokio::test]
async fn two_web_edits_in_one_millisecond_both_land() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(907);
    let r = write(
        &app,
        &cookie,
        vec![wr(&id, "exercise", json!({"name": "One"}), 0)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["records"][0]["changed_at_ms"], T0);
    let base = r.json["records"][0]["change_no"].as_i64().unwrap();

    let r = write(
        &app,
        &cookie,
        vec![wr(&id, "exercise", json!({"name": "Two"}), base)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["records"][0]["changed_at_ms"], T0 + 1);
    assert_eq!(r.json["records"][0]["change_no"], base + 1);
    assert_eq!(stored(&app, &id).record.data, json!({"name": "Two"}));
}

#[tokio::test]
async fn hidden_write_is_stored_hidden() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let b = stored(&app, BENCH);
    let mut w = wr(BENCH, "exercise", b.record.data.clone(), b.change_no);
    w["hidden"] = json!(true);
    let r = write(&app, &cookie, vec![w]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let now = stored(&app, BENCH);
    assert!(now.record.hidden);
    assert_eq!(now.record.data, b.record.data);
    assert_eq!(count(&app), 22);
}

#[tokio::test]
async fn device_pull_sees_web_writes() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let id = hex_id(908);
    let r = write(
        &app,
        &cookie,
        vec![wr(&id, "exercise", json!({"name": "Web"}), 0)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let p = pull(&app, &Auth::Bearer(token), 22, Some(W_DEV)).await;
    assert_eq!(p.status, 200, "{}", p.text);
    let recs = p.json["records"].as_array().unwrap();
    assert_eq!(recs.len(), 1);
    assert_eq!(recs[0]["id"], id.as_str());
    assert_eq!(recs[0]["writer"], server_writer(&app).as_str());
}

#[test]
fn data_depth_counts_nesting() {
    assert_eq!(data_depth(&json!({})), 1);
    assert_eq!(data_depth(&json!({"a": [{}]})), 3);
    assert_eq!(data_depth(&json!(5)), 0);
    assert_eq!(data_depth(&json!([])), 1);
    assert_eq!(data_depth(&json!({"a": 1, "b": {"c": [1, 2]}})), 3);

    let mut deep = json!({});
    for _ in 1..MAX_DATA_DEPTH {
        deep = json!({ "a": deep });
    }
    assert_eq!(data_depth(&deep), MAX_DATA_DEPTH);
    let req: WebWriteRequest = serde_json::from_value(json!({"records": [
        {"id": hex_id(1), "kind": "exercise", "hidden": false, "data": deep, "base_change_no": 0}
    ]}))
    .unwrap();
    assert!(req.validate().is_ok());
}
