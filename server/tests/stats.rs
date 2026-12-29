mod common;
use common::*;
use serde_json::{Value, json};
use workoutd::day::Day;
use workoutd::ids::seed_id;

fn bench() -> String {
    seed_id("exercise", "bench-press")
}
fn rows() -> String {
    seed_id("exercise", "bent-over-rows")
}
fn deads() -> String {
    seed_id("exercise", "deadlifts")
}

const TODAY: &str = "today=2026-12-24";

async fn get(app: &TestApp, auth: &Auth, path: &str) -> Resp {
    app.call("GET", path, None, auth).await
}

/// A device token on an app, for the stats calls.
async fn authed(app: &TestApp) -> Auth {
    Auth::Bearer(app.device_token("dev").await)
}

fn apply(app: &TestApp, records: Vec<workoutd::protocol::Record>) {
    workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &records).unwrap();
}

#[test]
fn day_arithmetic() {
    let d = |s: &str| Day::parse(s).unwrap();
    assert_eq!(d("2026-12-24").week_start().to_string(), "2026-12-21");
    assert_eq!(d("1970-01-01").week_start().to_string(), "1969-12-29");
    assert_eq!(d("2026-12-24").month_start().to_string(), "2026-12-01");
    assert_eq!(d("2026-12-24").plus(10).to_string(), "2027-01-03");
    assert_eq!(d("1970-01-01"), Day(0));
    assert!(Day::parse("2026-02-30").is_none());
    assert!(Day::parse("2026-2-3").is_none());
    assert!(Day::parse("2026-13-01").is_none());
    assert!(Day::parse("2026-12-24 ").is_none());
    assert!(Day::parse("2023-02-29").is_none());
    assert_eq!(d("2024-02-29").to_string(), "2024-02-29");
    assert_eq!(Day::from_ms_utc(T0).to_string(), "2026-12-24");
    assert_eq!(Day::from_ms_utc(-1).to_string(), "1969-12-31");
}

#[tokio::test]
async fn training_days_count_start_days_once() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    app.log_session("2026-12-21", &[(&bench(), 60000, 8)]);
    app.log_session("2026-12-23", &[(&rows(), 20000, 10)]);
    app.log_session("2026-12-14", &[(&bench(), 60000, 8)]);
    app.log_session("2026-12-07", &[(&bench(), 60000, 8)]);
    app.log_session("2026-12-07", &[(&rows(), 20000, 8)]);
    // 11-30: its only set is then hidden; 11-23: no sets at all.
    app.log_session("2026-11-30", &[(&bench(), 60000, 8)]);
    app.log_session("2026-11-23", &[]);
    {
        let [sets, sessions] = app
            .state
            .slices
            .records
            .all_of_kinds(["set", "session"])
            .unwrap();
        let hide: Vec<_> = sets
            .into_iter()
            .map(|p| p.record)
            .filter(|r| {
                r.data["session_id"].as_str().is_some_and(|s| {
                    sessions
                        .iter()
                        .map(|p| &p.record)
                        .any(|x| x.id == s && x.data["day"] == "2026-11-30")
                })
            })
            .collect();
        assert_eq!(hide.len(), 1);
        let mut h = hide[0].clone();
        h.hidden = true;
        h.changed_at_ms += 1000;
        h.writer = W_DEV.to_string();
        h.seq = Some(9000);
        workoutd::slices::records::seams::apply_versions(&app.state.slices.records, &[h]).unwrap();
    }
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/training-days?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["range"], "4w");
    assert_eq!(r.json["target"], 2);
    let weeks = r.json["weeks"].as_array().unwrap();
    let starts: Vec<_> = weeks.iter().map(|w| w["start"].as_str().unwrap()).collect();
    assert_eq!(
        starts,
        ["2026-11-30", "2026-12-07", "2026-12-14", "2026-12-21"]
    );
    let counts: Vec<_> = weeks.iter().map(|w| w["count"].as_i64().unwrap()).collect();
    assert_eq!(counts, [0, 1, 1, 2]);
    let ful: Vec<_> = weeks
        .iter()
        .map(|w| w["fulfilled"].as_bool().unwrap())
        .collect();
    assert_eq!(ful, [false, false, false, true]);
    assert_eq!(weeks[3]["days"], json!(["2026-12-21", "2026-12-23"]));
    assert_eq!(weeks[0]["days"], json!([]));

    let r = get(&app, &auth, &format!("/api/v1/stats/training-days?{TODAY}")).await;
    assert_eq!(r.json["range"], "12w");
    let weeks = r.json["weeks"].as_array().unwrap();
    assert_eq!(weeks.len(), 12);
    assert_eq!(weeks[0]["start"], "2026-10-05");

    // A later settings change of the weekly target.
    let settings = seed_id("settings", "main");
    apply(
        &app,
        vec![rec(
            "settings",
            &settings,
            T0 + 500,
            W_DEV,
            9100,
            json!({"weekly_target": 3}),
        )],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/training-days?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.json["target"], 3);
    assert_eq!(r.json["weeks"][3]["fulfilled"], false);
}

#[tokio::test]
async fn a_later_set_revives_a_hidden_session() {
    for (set_at, counts) in [(20, 1), (5, 0)] {
        let app = TestApp::new();
        let auth = authed(&app).await;
        let sid = hex_id(1);
        let mut session = rec(
            "session",
            &sid,
            T0 + 10,
            W_DEV,
            1,
            json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": "2026-12-21"}),
        );
        session.hidden = true;
        let set = rec(
            "set",
            &hex_id(2),
            T0 + set_at,
            W_DEV,
            2,
            json!({"session_id": sid, "exercise_id": bench(), "set_no": 1,
                "weight_g": 60000, "reps": 8, "logged_at_ms": T0 + set_at}),
        );
        apply(&app, vec![session, set]);
        let r = get(
            &app,
            &auth,
            &format!("/api/v1/stats/training-days?range=4w&{TODAY}"),
        )
        .await;
        assert_eq!(r.json["weeks"][3]["count"], counts, "set at +{set_at}");
    }
}

#[tokio::test]
async fn muscle_groups_count_main_and_helping() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    app.log_session(
        "2026-12-21",
        &[
            (&bench(), 60000, 8),
            (&bench(), 60000, 8),
            (&bench(), 60000, 8),
            (&rows(), 20000, 10),
            (&rows(), 20000, 10),
        ],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/muscle-groups?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["range"], "4w");
    let weeks = r.json["weeks"].as_array().unwrap();
    assert_eq!(weeks.len(), 4);
    assert_eq!(
        weeks[3]["groups"],
        json!({"chest": {"main": 3, "helping": 0, "volume_g": 1_440_000},
            "triceps": {"main": 0, "helping": 3, "volume_g": 0},
            "shoulders": {"main": 0, "helping": 3, "volume_g": 0},
            "back": {"main": 2, "helping": 0, "volume_g": 800_000},
            "biceps": {"main": 0, "helping": 2, "volume_g": 0},
            "traps": {"main": 0, "helping": 2, "volume_g": 0}})
    );
    assert_eq!(weeks[2]["groups"], json!({}));
    assert_eq!(weeks[3]["start"], "2026-12-21");
}

#[tokio::test]
async fn muscle_group_volume_counts_main_sets_only() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    app.log_session(
        "2026-12-21",
        &[(&bench(), 20000, 10), (&bench(), 20000, 10)],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/muscle-groups?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let week = &r.json["weeks"][3];
    assert_eq!(week["start"], "2026-12-21");
    assert_eq!(
        week["groups"]["chest"],
        json!({"main": 2, "helping": 0, "volume_g": 400_000})
    );
    assert_eq!(
        week["groups"]["triceps"],
        json!({"main": 0, "helping": 2, "volume_g": 0})
    );
}

#[tokio::test]
async fn session_points_name_their_session() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    // Logged newest first: each point names its own session, not the logging order.
    let later = app.log_session("2026-12-23", &[(&bench(), 60000, 8)]);
    let earlier = app.log_session("2026-12-21", &[(&bench(), 60000, 8)]);
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=4w&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["bucket"], "session");
    assert_eq!(r.json["points"][0]["session_id"], earlier.as_str());
    assert_eq!(r.json["points"][1]["session_id"], later.as_str());
}

#[tokio::test]
async fn month_points_have_no_session() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let start = Day::parse("2026-08-27").unwrap();
    for i in 0..101 {
        app.log_session(&start.plus(i).to_string(), &[(&bench(), 60000, 8)]);
    }
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=all&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["bucket"], "month");
    let points = r.json["points"].as_array().unwrap();
    assert!(!points.is_empty());
    for p in points {
        // The key is there and null, not missing.
        assert_eq!(p.get("session_id"), Some(&Value::Null), "{p}");
    }
}

#[tokio::test]
async fn exercise_series_marks_bests_like_the_mockup() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let d = deads();
    app.log_session("2026-10-05", &[(&d, 52500, 8), (&d, 50000, 10)]);
    app.log_session("2026-10-12", &[(&d, 55000, 8)]);
    app.log_session("2026-10-19", &[(&d, 55000, 6), (&d, 55000, 8)]);
    app.log_session("2026-10-26", &[(&d, 57500, 8)]);
    app.log_session("2026-11-02", &[(&d, 57500, 8)]);
    app.log_session("2026-11-16", &[(&d, 60000, 8)]);
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{d}?range=12w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["exercise_id"], d.as_str());
    assert_eq!(r.json["name"], "Deadlifts");
    assert_eq!(r.json["range"], "12w");
    assert_eq!(r.json["sessions"], 6);
    assert_eq!(r.json["bucket"], "session");
    let pts = r.json["points"].as_array().unwrap();
    let col = |k: &str| -> Vec<Value> { pts.iter().map(|p| p[k].clone()).collect() };
    assert_eq!(
        col("weight_g"),
        [52500, 55000, 55000, 57500, 57500, 60000].map(Value::from)
    );
    assert_eq!(col("reps"), [8, 8, 8, 8, 8, 8].map(Value::from));
    assert_eq!(
        col("best"),
        [false, true, false, true, false, true].map(Value::from)
    );
    assert_eq!(pts[0]["volume_g"], 920_000);
    assert_eq!(pts[0]["day"], "2026-10-05");

    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{d}?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.json["points"], json!([]));
    assert_eq!(r.json["sessions"], 0);

    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises?range=12w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let list = r.json["exercises"].as_array().unwrap();
    assert_eq!(list.len(), 15);
    let names: Vec<_> = list.iter().map(|e| e["name"].as_str().unwrap()).collect();
    let mut sorted = names.clone();
    sorted.sort();
    assert_eq!(names, sorted);
    let by = |n: &str| list.iter().find(|e| e["name"] == n).unwrap().clone();
    assert_eq!(by("Deadlifts")["sessions"], 6);
    assert_eq!(
        by("Deadlifts")["last"],
        json!({"day": "2026-11-16", "weight_g": 60000, "reps": 8})
    );
    assert_eq!(by("Bench press")["sessions"], 0);
    assert_eq!(by("Bench press")["last"], Value::Null);
    assert_eq!(by("Deadlifts")["exercise_id"], d.as_str());

    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises?range=4w&{TODAY}"),
    )
    .await;
    let list = r.json["exercises"].as_array().unwrap();
    let dl = list.iter().find(|e| e["name"] == "Deadlifts").unwrap();
    assert_eq!(dl["sessions"], 0);
    assert_eq!(dl["last"], Value::Null);

    // A dumbbell exercise without a "dumbbells" field counts two dumbbells (R45).
    app.log_session("2026-12-21", &[(&rows(), 20000, 10)]);
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=4w&{TODAY}", rows()),
    )
    .await;
    assert_eq!(r.json["points"][0]["volume_g"], 400_000);
}

#[tokio::test]
async fn dumbbells_field_overrides_the_default_count() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let id = hex_id(77);
    apply(
        &app,
        vec![rec(
            "exercise",
            &id,
            T0 + 1,
            W_DEV,
            1,
            json!({"name": "Odd", "primary": "chest", "secondary": [], "equipment": "dumbbell", "dumbbells": 3}),
        )],
    );
    app.log_session("2026-12-21", &[(&id, 1000, 10)]);
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{id}?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.json["points"][0]["volume_g"], 30_000);
}

#[tokio::test]
async fn long_series_bucket_by_month() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let d = deads();
    let start = Day::parse("2026-08-27").unwrap();
    for i in 0..120 {
        app.log_session(
            &start.plus(i).to_string(),
            &[(&d, 40000 + i as i64 * 100, 8)],
        );
    }
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{d}?range=all&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["bucket"], "month");
    assert_eq!(r.json["sessions"], 120);
    let days: Vec<_> = r.json["points"]
        .as_array()
        .unwrap()
        .iter()
        .map(|p| p["day"].as_str().unwrap().to_string())
        .collect();
    assert_eq!(
        days,
        [
            "2026-08-01",
            "2026-09-01",
            "2026-10-01",
            "2026-11-01",
            "2026-12-01"
        ]
    );
    // December's top set is the last day's; its volume sums all 24 sessions.
    let dec = &r.json["points"][4];
    assert_eq!(dec["weight_g"], 40000 + 119 * 100);
    assert_eq!(dec["best"], true);

    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{d}?range=12w&{TODAY}"),
    )
    .await;
    assert_eq!(r.json["bucket"], "session");
    assert_eq!(r.json["points"].as_array().unwrap().len(), 81);
}

#[tokio::test]
async fn stats_query_and_auth() {
    let app = TestApp::new();
    let cookie = app.account_cookie().await;
    let auth = Auth::Bearer(app.pair_with_cookie(&cookie, "dev").await);
    let r = get(&app, &auth, "/api/v1/stats/training-days?range=2w").await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (400, Some("bad_range"))
    );
    let r = get(&app, &auth, "/api/v1/stats/muscle-groups?today=2026-13-01").await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (400, Some("bad_today"))
    );
    let r = get(&app, &auth, "/api/v1/stats/exercises/not-an-exercise").await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (404, Some("not_found"))
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}", hex_id(5)),
    )
    .await;
    assert_eq!(
        (r.status, r.json["error"].as_str()),
        (404, Some("not_found"))
    );
    for p in [
        "/api/v1/stats/training-days",
        "/api/v1/stats/muscle-groups",
        "/api/v1/stats/exercises",
        &format!("/api/v1/stats/exercises/{}", deads()),
    ] {
        let r = get(&app, &Auth::None, p).await;
        assert_eq!(r.status, 401, "{p}");
        let r = get(&app, &auth, p).await;
        assert_eq!(r.status, 200, "{p}: {}", r.text);
    }
    let r = get(&app, &Auth::Cookie(cookie), "/api/v1/stats/training-days").await;
    assert_eq!(r.status, 200);
    // The default `today` is the server's clock: T0 is 2026-12-24 → the week of 12-21.
    assert_eq!(r.json["weeks"][11]["start"], "2026-12-21");
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/training-days?range=all&{TODAY}"),
    )
    .await;
    let weeks = r.json["weeks"].as_array().unwrap();
    assert_eq!(weeks.len(), 1);
    assert_eq!(weeks[0]["start"], "2026-12-21");
}

#[tokio::test]
async fn sets_without_session_or_exercise_are_skipped() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let sid = app.log_session("2026-12-21", &[]);
    apply(
        &app,
        vec![
            rec(
                "set",
                &hex_id(10),
                T0 + 100,
                W_DEV,
                100,
                json!({"session_id": hex_id(99), "exercise_id": bench(), "set_no": 1,
                    "weight_g": 60000, "reps": 8, "logged_at_ms": T0 + 100}),
            ),
            rec(
                "set",
                &hex_id(11),
                T0 + 101,
                W_DEV,
                101,
                json!({"session_id": sid, "exercise_id": hex_id(98), "set_no": 1,
                    "weight_g": 60000, "reps": 8, "logged_at_ms": T0 + 101}),
            ),
            rec(
                "set",
                &hex_id(12),
                T0 + 102,
                W_DEV,
                102,
                json!({"session_id": sid, "exercise_id": bench(), "set_no": 1,
                    "weight_g": "heavy", "reps": 8, "logged_at_ms": T0 + 102}),
            ),
        ],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/training-days?range=4w&{TODAY}"),
    )
    .await;
    let weeks = r.json["weeks"].as_array().unwrap();
    assert!(weeks.iter().all(|w| w["count"] == 0));
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/muscle-groups?range=4w&{TODAY}"),
    )
    .await;
    assert!(
        r.json["weeks"]
            .as_array()
            .unwrap()
            .iter()
            .all(|w| w["groups"] == json!({}))
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=4w&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.json["sessions"], 0);
}

#[tokio::test]
async fn range_all_is_capped_at_520_weeks() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    app.log_session("0001-01-01", &[(&bench(), 40000, 8)]);
    app.log_session("1970-01-01", &[(&bench(), 45000, 8)]);
    app.log_session("2026-12-21", &[(&bench(), 60000, 8)]);
    let monday = Day::parse("2026-12-21").unwrap();
    let first = monday.plus(-7 * 519).to_string();
    for p in ["training-days", "muscle-groups"] {
        let r = get(&app, &auth, &format!("/api/v1/stats/{p}?range=all&{TODAY}")).await;
        assert_eq!(r.status, 200, "{}", r.json["error"]);
        let weeks = r.json["weeks"].as_array().unwrap();
        assert_eq!(weeks.len(), 520, "{p}");
        assert_eq!(weeks[0]["start"], first.as_str(), "{p}");
        assert_eq!(weeks[519]["start"], "2026-12-21", "{p}");
    }
    // Sessions before the cap are outside the range.
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=all&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.json["sessions"], 1);
    assert_eq!(r.json["points"].as_array().unwrap().len(), 1);

    // A far `today` is bounded by the same cap.
    for p in ["training-days", "muscle-groups"] {
        let r = get(
            &app,
            &auth,
            &format!("/api/v1/stats/{p}?range=all&today=9999-12-31"),
        )
        .await;
        assert_eq!(r.status, 200, "{}", r.json["error"]);
        assert_eq!(r.json["weeks"].as_array().unwrap().len(), 520, "{p}");
    }
}

#[tokio::test]
async fn huge_values_saturate_the_volume() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    // Product overflow within one set, then sum overflow over two sets.
    app.log_session("2026-12-21", &[(&bench(), i64::MAX / 2, 3)]);
    app.log_session(
        "2026-12-23",
        &[(&bench(), i64::MAX, 1), (&bench(), i64::MAX, 1)],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=4w&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["points"][0]["volume_g"], i64::MAX);
    assert_eq!(r.json["points"][1]["volume_g"], i64::MAX);

    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/muscle-groups?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["weeks"][3]["groups"]["chest"]["volume_g"], i64::MAX);
}

#[tokio::test]
async fn min_logged_at_does_not_overflow() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let session = hex_id(500);
    let set = |n: u32, seq: i64, logged_at_ms: i64| {
        rec(
            "set",
            &hex_id(n),
            T0 + seq,
            W_DEV,
            seq,
            json!({"session_id": session, "exercise_id": bench(), "set_no": seq - 1,
                "weight_g": 60000, "reps": 8, "logged_at_ms": logged_at_ms}),
        )
    };
    apply(
        &app,
        vec![
            rec(
                "session",
                &session,
                T0 + 1,
                W_DEV,
                1,
                json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": "2026-12-21"}),
            ),
            set(501, 2, i64::MIN),
            set(502, 3, 0),
        ],
    );
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=all&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["points"][0]["weight_g"], 60000);

    // More than 100 sessions: the month bucket orders the same top sets.
    for i in 0..101 {
        app.log_session(
            &Day::parse("2026-08-01").unwrap().plus(i).to_string(),
            &[(&bench(), 50000, 8)],
        );
    }
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{}?range=all&{TODAY}", bench()),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["bucket"], "month");
}

#[tokio::test]
async fn month_bucket_reaches_121_points() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let mut monday = Day::parse("2016-06-06").unwrap();
    let last = Day::parse("2027-01-11").unwrap();
    while monday <= last {
        app.log_session(&monday.to_string(), &[(&bench(), 60000, 8)]);
        monday = monday.plus(7);
    }
    let r = get(
        &app,
        &auth,
        &format!(
            "/api/v1/stats/exercises/{}?range=all&today=2027-01-17",
            bench()
        ),
    )
    .await;
    assert_eq!(r.status, 200, "{}", r.text);
    assert_eq!(r.json["bucket"], "month");
    let pts = r.json["points"].as_array().unwrap();
    assert_eq!(pts.len(), 121);
    assert_eq!(pts[0]["day"], "2017-01-01");
    assert_eq!(pts[120]["day"], "2027-01-01");
}

/// The device's `decode_exercise` refuses these, and its sets then count nowhere (GLOSSARY "Counted").
#[tokio::test]
async fn an_exercise_the_device_refuses_counts_no_sets() {
    let good = json!({"name": "Odd", "primary": "chest", "secondary": ["triceps"], "equipment": "barbell"});
    let bad = [
        ("name", None),
        ("name", Some(json!(7))),
        ("primary", None),
        ("primary", Some(json!("neck"))),
        ("secondary", Some(json!(null))),
        ("secondary", Some(json!("triceps"))),
        ("secondary", Some(json!(["triceps", "neck"]))),
        ("secondary", Some(json!([1]))),
        ("equipment", None),
        ("equipment", Some(json!("cable"))),
    ];
    for (key, value) in bad {
        let mut data = good.clone();
        match &value {
            Some(v) => data[key] = v.clone(),
            None => {
                data.as_object_mut().unwrap().remove(key);
            }
        }
        let app = TestApp::new();
        let auth = authed(&app).await;
        let id = hex_id(77);
        apply(&app, vec![rec("exercise", &id, T0 + 1, W_DEV, 1, data)]);
        app.log_session("2026-12-21", &[(&id, 1000, 10)]);
        let case = format!("{key}: {value:?}");

        let r = get(
            &app,
            &auth,
            &format!("/api/v1/stats/training-days?range=4w&{TODAY}"),
        )
        .await;
        let weeks = r.json["weeks"].as_array().unwrap();
        assert!(weeks.iter().all(|w| w["count"] == 0), "{case}");
        let r = get(
            &app,
            &auth,
            &format!("/api/v1/stats/exercises/{id}?range=4w&{TODAY}"),
        )
        .await;
        assert_eq!(r.status, 404, "{case}");
    }
}

#[tokio::test]
async fn an_exercise_without_secondary_groups_still_counts() {
    let app = TestApp::new();
    let auth = authed(&app).await;
    let id = hex_id(77);
    let data = json!({"name": "Odd", "primary": "chest", "equipment": "bodyweight"});
    apply(&app, vec![rec("exercise", &id, T0 + 1, W_DEV, 1, data)]);
    app.log_session("2026-12-21", &[(&id, 0, 10)]);
    let r = get(
        &app,
        &auth,
        &format!("/api/v1/stats/exercises/{id}?range=4w&{TODAY}"),
    )
    .await;
    assert_eq!(r.json["sessions"], 1);
}
