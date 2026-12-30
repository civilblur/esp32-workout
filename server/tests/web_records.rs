//! Web writes: `POST /api/v1/records` (W6, Review Focus 1, 2 and 5).

mod common;
use common::*;
use serde_json::{Value, json};
use workoutd::protocol::{MAX_DATA_DEPTH, MAX_HOW_BYTES, WebWriteRequest};
use workoutd::slices::records::data_depth;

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
    app.state
        .slices
        .records
        .get(id)
        .unwrap()
        .expect("record is stored")
}

fn max_no(app: &TestApp) -> i64 {
    app.state.slices.records.max_change_no().unwrap()
}

fn count(app: &TestApp) -> i64 {
    app.state.slices.records.count().unwrap()
}

fn server_writer(app: &TestApp) -> String {
    app.state.slices.db.server_writer().unwrap()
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
    assert_eq!(max_no(&app), 23);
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
    assert_eq!(now.change_no, 24);
    assert_eq!(count(&app), 23);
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
    // The content type is checked before the body is read: an over-1 MiB text body is 415, not 413.
    let r = app
        .call_raw(
            "POST",
            "/api/v1/records",
            "text/plain",
            vec![b'x'; 1_100_000],
            &Auth::Cookie(cookie.clone()),
        )
        .await;
    assert_eq!(r.status, 415, "{}", r.text);
    assert_eq!(r.json["error"], "not_json");
    assert_eq!(count(&app), before);
    assert_eq!(max_no(&app), 23);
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
    assert_eq!(max_no(&app), 23);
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
    assert_eq!(max_no(&app), 23);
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
    assert_eq!(count(&app), 23);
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
    assert_eq!(max_no(&app), 23);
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
        (
            "bad_how",
            wr(
                &hex_id(905),
                "exercise",
                json!({"name": "x", "how": "x".repeat(MAX_HOW_BYTES + 1)}),
                0,
            ),
        ),
        // Bytes, not characters: 300 two-byte letters and one more.
        (
            "bad_how",
            wr(
                &hex_id(905),
                "exercise",
                json!({"name": "x", "how": "\u{e4}".repeat(MAX_HOW_BYTES / 2) + "a"}),
                0,
            ),
        ),
        (
            "bad_how",
            wr(&hex_id(905), "exercise", json!({"name": "x", "how": 7}), 0),
        ),
        (
            "bad_how",
            wr(
                &hex_id(905),
                "exercise",
                json!({"name": "x", "how": ["1. Up"]}),
                0,
            ),
        ),
        ("bad_base", wr(&hex_id(905), "exercise", json!({}), -1)),
        ("duplicate_id", good()),
    ];
    for (code, bad) in cases {
        let r = write(&app, &cookie, vec![good(), bad]).await;
        assert_eq!(r.status, 422, "{code}: {}", r.text);
        assert_eq!(r.json["error"], "invalid_record", "{code}");
        assert_eq!(r.json["detail"], code);
        assert_eq!(r.json["index"], 1, "{code}");
        assert_eq!(count(&app), 23, "{code}");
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

    assert_eq!(count(&app), 23);
    assert_eq!(max_no(&app), 23);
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
    assert_eq!(count(&app), 23);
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
    let p = pull(&app, &Auth::Bearer(token), 23, Some(W_DEV)).await;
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
    assert!(workoutd::slices::records::seams::validate_web(&req).is_ok());
}

/// A device-logged session and one set in it, pushed as `W_DEV`. Returns (session id, set id).
async fn logged_set(app: &TestApp, token: &str) -> (String, String) {
    let (session, set) = (hex_id(3000), hex_id(3001));
    let r = push(
        app,
        token,
        &batch(
            W_DEV,
            vec![
                rec(
                    "session",
                    &session,
                    T0 - 2_000,
                    W_DEV,
                    1,
                    json!({"routine_id": null, "variant": null, "started_at_ms": T0 - 2_000,
                        "day": "2026-12-24"}),
                ),
                rec(
                    "set",
                    &set,
                    T0 - 1_000,
                    W_DEV,
                    2,
                    json!({"session_id": session, "exercise_id": BENCH, "set_no": 1,
                        "weight_g": 60_000, "reps": 8, "logged_at_ms": T0 - 1_000}),
                ),
            ],
        ),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["stored"], 2);
    (session, set)
}

fn assert_logged_record(r: &Resp, index: usize) {
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["error"], "invalid_record");
    assert_eq!(r.json["detail"], "logged_record");
    assert_eq!(r.json["index"], index);
}

#[tokio::test]
async fn stored_set_cannot_be_written() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (_, set) = logged_set(&app, &token).await;
    let before = stored(&app, &set);
    let max = max_no(&app);

    let mut changed = before.record.data.clone();
    changed["weight_g"] = json!(1);
    let mut added = before.record.data.clone();
    added["note"] = json!("x");
    for (i, data) in [changed, added].into_iter().enumerate() {
        let w = wr(&set, "set", data, before.change_no);
        let r = write(
            &app,
            &cookie,
            vec![
                wr(
                    &hex_id(3100 + i as u32),
                    "exercise",
                    json!({"name": "A"}),
                    0,
                ),
                w,
            ],
        )
        .await;
        assert_logged_record(&r, 1);
    }
    let after = stored(&app, &set);
    assert_eq!(after, before);
    assert_eq!(after.record.writer, W_DEV);
    assert_eq!(max_no(&app), max);
    assert_eq!(count(&app), 25);
}

#[tokio::test]
async fn new_set_can_be_written() {
    // Plan 5b's web session logs sets: a new one (base 0) is a plain web write.
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(3200);
    let data = json!({"session_id": hex_id(3201), "exercise_id": BENCH, "set_no": 1,
        "weight_g": 60_000, "reps": 8, "logged_at_ms": T0});
    let r = write(&app, &cookie, vec![wr(&id, "set", data.clone(), 0)]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(stored(&app, &id).record.data, data);
}

#[tokio::test]
async fn session_data_cannot_change() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (session, _) = logged_set(&app, &token).await;
    let before = stored(&app, &session);
    let max = max_no(&app);

    let mut moved = before.record.data.clone();
    moved["day"] = json!("2026-12-23");
    let r = write(
        &app,
        &cookie,
        vec![wr(&session, "session", moved, before.change_no)],
    )
    .await;
    assert_logged_record(&r, 0);

    let mut added = before.record.data.clone();
    added["note"] = json!("x");
    let mut hide = wr(&session, "session", added, before.change_no);
    hide["hidden"] = json!(true);
    let r = write(&app, &cookie, vec![hide]).await;
    assert_logged_record(&r, 0);

    assert_eq!(stored(&app, &session), before);
    assert_eq!(max_no(&app), max);
}

#[tokio::test]
async fn session_hide_and_unhide_keep_the_stored_data() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (session, _) = logged_set(&app, &token).await;
    let before = stored(&app, &session);

    let mut hide = wr(
        &session,
        "session",
        before.record.data.clone(),
        before.change_no,
    );
    hide["hidden"] = json!(true);
    let r = write(&app, &cookie, vec![hide]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let hidden = stored(&app, &session);
    assert!(hidden.record.hidden);
    assert_eq!(hidden.record.data, before.record.data);
    assert_eq!(hidden.record.writer, server_writer(&app));

    let show = wr(
        &session,
        "session",
        before.record.data.clone(),
        hidden.change_no,
    );
    let r = write(&app, &cookie, vec![show]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let shown = stored(&app, &session);
    assert!(!shown.record.hidden);
    assert_eq!(shown.record.data, before.record.data);
    assert_eq!(shown.record.changed_at_ms, T0 + 1);
}

#[tokio::test]
async fn write_that_cannot_win_rolls_back_the_whole_batch() {
    // A stored version at the end of time from the server's own writer is a full tie: the web write
    // cannot win it. The batch's first record was already written when this is found; it must go too.
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(3300);
    let end = workoutd::protocol::Record {
        id: id.clone(),
        kind: "exercise".into(),
        changed_at_ms: i64::MAX,
        approx: false,
        writer: server_writer(&app),
        seq: None,
        hidden: false,
        data: json!({"name": "End"}),
    };
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[end]).unwrap();
    let before = stored(&app, &id);
    let (n, max) = (count(&app), max_no(&app));

    let r = write(
        &app,
        &cookie,
        vec![
            wr(&hex_id(3301), "exercise", json!({"name": "New"}), 0),
            wr(&id, "exercise", json!({"name": "Web"}), before.change_no),
        ],
    )
    .await;
    assert_eq!(r.status, 500, "{}", r.text);
    assert_eq!(r.json["error"], "internal");
    assert_eq!(count(&app), n);
    assert_eq!(max_no(&app), max);
    assert_eq!(stored(&app, &id), before);
}

#[tokio::test]
async fn an_exercise_how_to_is_stored_and_pulled() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let before = stored(&app, BENCH);
    let mut data = before.record.data;
    let how = "1. Lie down.\n2. Press up.\n3. Avoid bouncing.";
    data["how"] = json!(how);
    let r = write(
        &app,
        &cookie,
        vec![wr(BENCH, "exercise", data, before.change_no)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["records"][0]["data"]["how"], how);
    let token = app.pair_with_cookie(&cookie, "Board").await;
    let page = pull(&app, &Auth::Bearer(token), before.change_no, None).await;
    assert_eq!(page.status, 200, "{}", page.text);
    let pulled = page.json["records"]
        .as_array()
        .unwrap()
        .iter()
        .find(|r| r["id"] == BENCH)
        .expect("the edit is pulled");
    assert_eq!(pulled["data"]["how"], how);
}

#[tokio::test]
async fn a_how_to_within_the_cap_or_none_is_a_plain_write() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let cases = [
        json!({"name": "a", "how": "x".repeat(MAX_HOW_BYTES)}),
        json!({"name": "b", "how": "\u{e4}".repeat(MAX_HOW_BYTES / 2)}),
        json!({"name": "c", "how": ""}),
        json!({"name": "d", "how": null}),
        json!({"name": "e"}),
    ];
    for (n, data) in cases.into_iter().enumerate() {
        let id = hex_id(950 + n as u32);
        let r = write(&app, &cookie, vec![wr(&id, "exercise", data, 0)]).await;
        assert_eq!(r.status, 200, "{n}: {}", r.text);
    }
    // Only an exercise's `how` is read: another kind's is its own business.
    let other = json!({"how": "x".repeat(MAX_HOW_BYTES + 1)});
    let r = write(&app, &cookie, vec![wr(&hex_id(960), "routine", other, 0)]).await;
    assert_eq!(r.status, 200, "{}", r.text);
}

/// The `change_no` of the first record in a 200 reply.
fn change_no(r: &Resp) -> i64 {
    assert_eq!(r.status, 200, "{}", r.text);
    r.json["records"][0]["change_no"].as_i64().unwrap()
}

#[tokio::test]
async fn repeated_write_is_answered_with_the_stored_version() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(3400);
    let data = json!({"session_id": hex_id(3401), "exercise_id": BENCH, "set_no": 1,
        "weight_g": 60_000, "reps": 8, "logged_at_ms": T0});
    let first = write(&app, &cookie, vec![wr(&id, "set", data.clone(), 0)]).await;
    let no = change_no(&first);

    let again = write(&app, &cookie, vec![wr(&id, "set", data, 0)]).await;
    assert_eq!(change_no(&again), no);
    assert_eq!(again.json["records"], first.json["records"]);
    assert_eq!(max_no(&app), no);
    let p = pull(&app, &Auth::Cookie(cookie), no, None).await;
    assert_eq!(p.status, 200, "{}", p.text);
    assert_eq!(p.json["records"], json!([]));
}

#[tokio::test]
async fn repeated_write_of_a_hide() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (_, set) = logged_set(&app, &token).await;
    let before = stored(&app, &set);
    let mut hide = wr(&set, "set", before.record.data, before.change_no);
    hide["hidden"] = json!(true);
    let first = write(&app, &cookie, vec![hide.clone()]).await;
    let no = change_no(&first);

    let again = write(&app, &cookie, vec![hide]).await;
    assert_eq!(change_no(&again), no);
    assert_eq!(again.json["records"], first.json["records"]);
    assert_eq!(max_no(&app), no);
}

/// The logged session with `key` set to `value`, written over the stored version.
async fn write_session_key(key: &str, value: Value) -> (TestApp, String, Resp, String, Value) {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (session, _) = logged_set(&app, &token).await;
    let before = stored(&app, &session);
    let mut data = before.record.data;
    data[key] = value;
    let r = write(
        &app,
        &cookie,
        vec![wr(&session, "session", data.clone(), before.change_no)],
    )
    .await;
    (app, cookie, r, session, data)
}

#[tokio::test]
async fn web_write_may_move_rest_end() {
    let rest = json!({"set_id": hex_id(3001), "ends_at_ms": T0 + 90_000});
    let (app, cookie, r, session, data) = write_session_key("rest", rest).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let now = stored(&app, &session);
    assert_eq!(now.record.data, data);

    // And a stored `rest` may move again.
    let mut later = data;
    later["rest"]["ends_at_ms"] = json!(T0 + 150_000);
    let r = write(
        &app,
        &cookie,
        vec![wr(&session, "session", later.clone(), now.change_no)],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(stored(&app, &session).record.data, later);
}

#[tokio::test]
async fn web_write_may_change_session_variant() {
    let (app, _, r, session, data) = write_session_key("variant", json!(2)).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(stored(&app, &session).record.data, data);
}

#[tokio::test]
async fn web_write_may_not_change_session_day() {
    for (key, value) in [
        ("day", json!("2026-12-23")),
        ("routine_id", json!(hex_id(5))),
        ("started_at_ms", json!(T0)),
    ] {
        let (app, _, r, session, data) = write_session_key(key, value).await;
        assert_logged_record(&r, 0);
        assert_ne!(stored(&app, &session).record.data, data, "{key}");
    }
}

#[tokio::test]
async fn web_write_may_hide_a_set() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (_, set) = logged_set(&app, &token).await;
    let before = stored(&app, &set);
    let mut hide = wr(&set, "set", before.record.data.clone(), before.change_no);
    hide["hidden"] = json!(true);
    let r = write(&app, &cookie, vec![hide]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let now = stored(&app, &set);
    assert!(now.record.hidden);
    assert_eq!(now.record.data, before.record.data);
    assert_eq!(now.record.writer, server_writer(&app));
}

#[tokio::test]
async fn web_write_may_not_change_a_set() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let (_, set) = logged_set(&app, &token).await;
    let before = stored(&app, &set);
    let mut data = before.record.data.clone();
    data["weight_g"] = json!(62_500);
    let mut w = wr(&set, "set", data, before.change_no);
    for hidden in [false, true] {
        w["hidden"] = json!(hidden);
        let r = write(&app, &cookie, vec![w.clone()]).await;
        assert_logged_record(&r, 0);
    }
    assert_eq!(stored(&app, &set), before);
}

#[tokio::test]
async fn bad_set_is_refused() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let set = |weight_g: Value, reps: Value| {
        json!({"session_id": hex_id(3501), "exercise_id": BENCH, "set_no": 1,
            "weight_g": weight_g, "reps": reps, "logged_at_ms": T0})
    };
    let good = |n: u32| wr(&hex_id(n), "set", set(json!(0), json!(0)), 0);
    let mut no_weight = set(json!(0), json!(8));
    no_weight.as_object_mut().unwrap().remove("weight_g");
    let bad = [
        set(json!(-250), json!(8)),
        set(json!("8000"), json!(8)),
        set(json!(8000.5), json!(8)),
        set(json!(500_250), json!(8)),
        set(json!(8000), json!(101)),
        set(json!(8000), json!(-1)),
        set(json!(8000), json!(null)),
        no_weight,
    ];
    for data in bad {
        let r = write(
            &app,
            &cookie,
            vec![good(3502), wr(&hex_id(3503), "set", data.clone(), 0)],
        )
        .await;
        assert_eq!(r.status, 422, "{data}: {}", r.text);
        assert_eq!(r.json["error"], "invalid_record", "{data}");
        assert_eq!(r.json["detail"], "bad_set", "{data}");
        assert_eq!(r.json["index"], 1, "{data}");
        assert_eq!(count(&app), 23, "{data}");
    }

    // The limits themselves are allowed.
    let top = wr(&hex_id(3504), "set", set(json!(500_000), json!(100)), 0);
    let r = write(&app, &cookie, vec![good(3505), top]).await;
    assert_eq!(r.status, 200, "{}", r.text);
}

/// R8: a device may have stored numbers the web would refuse; the web can still hide that set.
#[tokio::test]
async fn a_pushed_set_outside_the_limits_can_be_hidden() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let token = app.pair_with_cookie(&cookie, "dev").await;
    let id = hex_id(3600);
    let data = json!({"session_id": hex_id(3601), "exercise_id": BENCH, "set_no": 1,
        "weight_g": 600_000, "reps": 200, "logged_at_ms": T0});
    let dev = rec("set", &id, T0 - 1_000, W_DEV, 1, data.clone());
    let r = push(&app, &token, &batch(W_DEV, vec![dev])).await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["stored"], 1);
    let mut hide = wr(&id, "set", data, stored(&app, &id).change_no);
    hide["hidden"] = json!(true);
    let r = write(&app, &cookie, vec![hide]).await;
    assert_eq!(r.status, 200, "{}", r.text);
}

/// Two web writes of one new record on the same base at once: the owner's lock lets one store and the other find the
/// record changed (Review Focus 2).
#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn two_writes_on_one_base_store_one() {
    let app = std::sync::Arc::new(TestApp::new());
    let cookie = app.account_cookie().await;
    let id = hex_id(950);
    let start = std::sync::Arc::new(tokio::sync::Barrier::new(2));
    let tasks: Vec<_> = ["First", "Second"]
        .into_iter()
        .map(|name| {
            let (app, cookie, id, start) = (app.clone(), cookie.clone(), id.clone(), start.clone());
            tokio::spawn(async move {
                start.wait().await;
                write(
                    &app,
                    &cookie,
                    vec![wr(&id, "exercise", json!({"name": name}), 0)],
                )
                .await
            })
        })
        .collect();
    let mut replies = Vec::new();
    for t in tasks {
        replies.push(t.await.unwrap());
    }
    replies.sort_by_key(|r| r.status);
    assert_eq!(replies[0].status, 200, "{}", replies[0].text);
    assert_eq!(replies[1].status, 409, "{}", replies[1].text);
    assert_eq!(replies[1].json["error"], "stale");
    assert_eq!(replies[1].json["index"], 0);
    assert_eq!(
        stored(&app, &id).record.data,
        replies[0].json["records"][0]["data"]
    );
}

#[tokio::test]
async fn a_web_write_with_a_control_character_is_422() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let before = max_no(&app);
    let base = stored(&app, BENCH).change_no;
    let r = write(
        &app,
        &cookie,
        vec![wr(
            BENCH,
            "exercise",
            bench_named(&app, "Bench\u{0000}"),
            base,
        )],
    )
    .await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(
        r.json,
        json!({"error": "invalid_record", "detail": "bad_text", "index": 0, "field": "name"})
    );
    assert_eq!(max_no(&app), before);
    // An out-of-range field is bad_value with its field.
    let mut d = stored(&app, BENCH).record.data;
    d["sets"] = json!(11);
    let r = write(&app, &cookie, vec![wr(BENCH, "exercise", d, base)]).await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(
        r.json,
        json!({"error": "invalid_record", "detail": "bad_value", "index": 0, "field": "sets"})
    );
}

#[tokio::test]
async fn an_unchanged_old_field_is_not_checked() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(77);
    let mut old = stored(&app, BENCH).record.data;
    old["name"] = json!("N".repeat(60));
    // Stored before the rules (as the board may store it): by the conflict rule alone.
    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[rec("exercise", &id, T0, W_DEV, 1, old.clone())],
    )
    .unwrap();
    let base = stored(&app, &id).change_no;
    let mut note = old.clone();
    note["note"] = json!("seat at 4");
    let r = write(&app, &cookie, vec![wr(&id, "exercise", note, base)]).await;
    assert_eq!(r.status, 200, "{}", r.text);
    let base = stored(&app, &id).change_no;
    let mut renamed = stored(&app, &id).record.data;
    renamed["name"] = json!("M".repeat(60));
    let r = write(&app, &cookie, vec![wr(&id, "exercise", renamed, base)]).await;
    assert_eq!(r.status, 422, "{}", r.text);
    assert_eq!(r.json["detail"], "bad_value");
    assert_eq!(r.json["field"], "name");
}

#[tokio::test]
async fn a_board_push_is_not_checked() {
    let app = TestApp::new();
    let token = app.device_token("board").await;
    let mut data = stored(&app, BENCH).record.data;
    data["name"] = json!("N".repeat(60));
    data["note"] = json!("tab\there");
    let id = hex_id(78);
    let r = push(
        &app,
        &token,
        &batch(W_DEV, vec![rec("exercise", &id, T0, W_DEV, 1, data)]),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["stored"], 1);
    assert_eq!(stored(&app, &id).record.data["name"], "N".repeat(60));
}

#[tokio::test]
async fn a_hide_of_an_old_record_is_not_checked() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let id = hex_id(79);
    let mut old = stored(&app, BENCH).record.data;
    old["note"] = json!("tab\there");
    workoutd::slices::records::seams::apply_versions(
        &app.state.slices.records,
        &[rec("exercise", &id, T0, W_DEV, 1, old.clone())],
    )
    .unwrap();
    let base = stored(&app, &id).change_no;
    let r = write(
        &app,
        &cookie,
        vec![json!({"id": id, "kind": "exercise", "hidden": true, "data": old, "base_change_no": base})],
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
}
