use super::index::{LiveIndex, find_next};
use super::*;
use crate::clock::FixedClock;
use crate::protocol::{PulledRecord, PushRequest, Record};
use crate::slices::db::Store;
use serde_json::{Value, json};
use std::time::Instant;

const T0: i64 = 1_797_872_520_000;
const WRITER: &str = "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1";

fn fixture() -> Value {
    let path = concat!(
        env!("CARGO_MANIFEST_DIR"),
        "/../protocol/fixtures/live-state.json"
    );
    serde_json::from_str(&std::fs::read_to_string(path).unwrap()).unwrap()
}

fn pulled(v: &Value, change_no: i64) -> PulledRecord {
    PulledRecord {
        record: Record {
            id: v["id"].as_str().unwrap().into(),
            kind: v["kind"].as_str().unwrap().into(),
            changed_at_ms: v["changed_at_ms"].as_i64().unwrap(),
            approx: false,
            writer: WRITER.into(),
            seq: None,
            hidden: v["hidden"].as_bool().unwrap_or(false),
            data: v["data"].clone(),
        },
        change_no,
    }
}

fn settings(gap_min: i64) -> Value {
    json!({"id": "f0000000000000000000000000000001", "kind": "settings", "changed_at_ms": 1, "hidden": false,
           "data": {"weekly_target": 2, "session_gap_min": gap_min}})
}

/// The index over `records` in order, each its own version.
fn index_of(records: &[Value]) -> LiveIndex {
    let mut index = LiveIndex::default();
    let pulled: Vec<_> = records
        .iter()
        .enumerate()
        .map(|(i, v)| pulled(v, i as i64 + 1))
        .collect();
    index.apply(&pulled);
    index
}

fn decided(index: &LiveIndex, now_ms: i64) -> Value {
    serde_json::to_value(index.decide(now_ms)).unwrap()
}

fn world(case: &Value, own: Vec<Value>) -> Vec<Value> {
    let f = fixture();
    let mut records: Vec<Value> = f["base_records"].as_array().unwrap().clone();
    records.push(settings(case["gap_min"].as_i64().unwrap_or(120)));
    records.extend(own);
    records
}

#[test]
fn fixture_state_cases() {
    for case in fixture()["state_cases"].as_array().unwrap() {
        let index = index_of(&world(case, case["records"].as_array().unwrap().clone()));
        assert_eq!(
            decided(&index, case["now_ms"].as_i64().unwrap()),
            case["session"],
            "{}",
            case["name"]
        );
    }
}

fn hex(prefix: &str, n: u32) -> String {
    let s = format!("{n:x}");
    format!("{prefix}{}{s}", "0".repeat(32 - prefix.len() - s.len()))
}

fn session_rec(n: u32, routine: Value, start: i64, rest: Value) -> Value {
    let mut data = json!({"routine_id": routine, "variant": null, "started_at_ms": start, "day": "2026-12-21"});
    if !rest.is_null() {
        data["rest"] = rest;
    }
    json!({"id": hex("5", n), "kind": "session", "changed_at_ms": start, "hidden": false, "data": data})
}

fn set_rec(id: &str, session: &str, exercise: &str, at: i64, hidden: bool) -> Value {
    json!({"id": id, "kind": "set", "changed_at_ms": at, "hidden": hidden,
           "data": {"session_id": session, "exercise_id": exercise, "set_no": 1, "weight_g": 50000, "reps": 10,
                    "logged_at_ms": at}})
}

#[test]
fn fixture_end_cases() {
    let e1 = hex("e", 1);
    for case in fixture()["end_cases"].as_array().unwrap() {
        let mut own = vec![
            json!({"id": e1, "kind": "exercise", "changed_at_ms": 0, "hidden": false,
                   "data": {"name": "Bench", "primary": "chest", "secondary": [], "equipment": "barbell",
                            "sets": 3, "reps": 10, "rest_s": case["rest_s"]}}),
            session_rec(1, Value::Null, T0, case["legacy"].clone()),
        ];
        let mut last = 0;
        for s in case["sets"].as_array().unwrap() {
            let at = s["logged_at_ms"].as_i64().unwrap();
            let hidden = s["hidden"].as_bool().unwrap();
            if !hidden {
                last = last.max(at);
            }
            own.push(set_rec(
                s["id"].as_str().unwrap(),
                &hex("5", 1),
                &e1,
                at,
                hidden,
            ));
        }
        let mut changes = case["changes"].as_array().unwrap().clone();
        changes.sort_by_key(|c| c["changed_at_ms"].as_i64());
        for c in changes {
            own.push(json!({"id": c["id"], "kind": "rest_change", "changed_at_ms": c["changed_at_ms"],
                            "hidden": c["hidden"], "data": {"session_id": c["session_id"], "set_id": c["set_id"],
                                                            "add_ms": c["add_ms"]}}));
        }
        let index = index_of(&world(case, own));
        let end = &decided(&index, last + 1)["rest"]["ends_at_ms"];
        assert_eq!(end, &case["end_ms"], "{}", case["name"]);
    }
}

#[test]
fn fixture_order_cases() {
    let e1 = hex("e", 1);
    for case in fixture()["order_cases"].as_array().unwrap() {
        let mut own = vec![session_rec(1, Value::Null, T0, Value::Null)];
        for s in case["sets"].as_array().unwrap() {
            own.push(set_rec(
                s["id"].as_str().unwrap(),
                &hex("5", 1),
                &e1,
                s["logged_at_ms"].as_i64().unwrap(),
                false,
            ));
        }
        let index = index_of(&world(case, own));
        assert_eq!(
            decided(&index, T0 + 10)["last_set"]["id"],
            case["last_id"],
            "{}",
            case["name"]
        );
    }
}

#[test]
fn fixture_next_cases() {
    for case in fixture()["next_cases"].as_array().unwrap() {
        let rows: Vec<(String, i64, i64, bool)> = case["rows"]
            .as_array()
            .unwrap()
            .iter()
            .map(|r| {
                let id = r["exercise_id"].as_str().unwrap().to_string();
                (
                    id,
                    r["done"].as_i64().unwrap(),
                    r["sets"].as_i64().unwrap(),
                    r["hidden"].as_bool().unwrap(),
                )
            })
            .collect();
        let next = find_next(&rows, case["last_exercise_id"].as_str().unwrap());
        assert_eq!(json!(next), case["next"], "{}", case["name"]);
    }
}

#[test]
fn fixture_twin_cases() {
    let e1 = hex("e", 1);
    for case in fixture()["twin_cases"].as_array().unwrap() {
        let mut own = Vec::new();
        for (i, s) in case["sessions"].as_array().unwrap().iter().enumerate() {
            let id = s["id"].as_str().unwrap();
            own.push(
                json!({"id": id, "kind": "session", "changed_at_ms": 0, "hidden": false,
                            "data": {"routine_id": s["routine_id"], "variant": 1,
                                     "started_at_ms": s["started_at_ms"], "day": "2026-12-21"}}),
            );
            own.push(set_rec(
                &hex("5e", i as u32 + 1),
                id,
                &e1,
                s["last_set_ms"].as_i64().unwrap(),
                false,
            ));
        }
        let got = decided(
            &index_of(&world(case, own)),
            case["now_ms"].as_i64().unwrap(),
        );
        assert_eq!(got["id"], case["canonical_id"], "{}", case["name"]);
        assert_eq!(got["twins"], case["twins"], "{}", case["name"]);
    }
}

#[test]
fn a_newer_version_of_a_set_replaces_the_old_one_in_the_index() {
    let case = json!({"gap_min": 120});
    let e1 = hex("e", 1);
    let s1 = hex("5", 1);
    let mut records = world(&case, vec![session_rec(1, Value::Null, T0, Value::Null)]);
    records.push(set_rec(&hex("5e", 1), &s1, &e1, T0, false));
    records.push(set_rec(&hex("5e", 2), &s1, &e1, T0 + 1000, false));
    let mut index = index_of(&records);
    assert_eq!(decided(&index, T0 + 2000)["next"]["set_no"], 3);
    // Hidden by a later version: it leaves the order and the counts.
    index.apply(&[pulled(
        &set_rec(&hex("5e", 2), &s1, &e1, T0 + 1000, true),
        100,
    )]);
    let got = decided(&index, T0 + 2000);
    assert_eq!(got["last_set"]["id"], hex("5e", 1));
    assert_eq!(got["next"]["set_no"], 2);
    // Its data changed by a board push: moved in the order.
    index.apply(&[pulled(
        &set_rec(&hex("5e", 1), &s1, &e1, T0 + 5000, false),
        101,
    )]);
    assert_eq!(
        decided(&index, T0 + 6000)["last_set"]["logged_at_ms"],
        T0 + 5000
    );
}

// The task, over a real store.

fn slice(now: i64) -> (Arc<LiveSession>, Arc<Records>, Arc<FixedClock>, Arc<Store>) {
    let db = Arc::new(Store::open_in_memory().unwrap());
    let clock = Arc::new(FixedClock::new(now));
    let records = Arc::new(Records::new(db.clone(), clock.clone()).unwrap());
    (
        LiveSession::new(records.clone(), clock.clone()),
        records,
        clock,
        db,
    )
}

fn push(records: &Records, seq: i64, items: &[Value]) {
    let req = PushRequest {
        writer: WRITER.into(),
        sent_at_ms: T0,
        records: items
            .iter()
            .enumerate()
            .map(|(i, v)| Record {
                seq: Some(seq + i as i64),
                ..pulled(v, 0).record
            })
            .collect(),
    };
    records.push(&req).unwrap();
}

fn base_world(records: &Records) -> i64 {
    let f = fixture();
    let mut items: Vec<Value> = f["base_records"].as_array().unwrap().clone();
    items.push(session_rec(1, json!(hex("a", 1)), T0, Value::Null));
    push(records, 1, &items);
    items.len() as i64 + 1
}

fn published(live: &LiveSession) -> Arc<Published> {
    live.tx.borrow().clone().expect("published")
}

#[test]
fn nothing_is_published_before_the_first_load() {
    let (live, _, _, _) = slice(T0);
    assert!(live.tx.borrow().is_none());
    live.refresh().unwrap();
    assert!(live.tx.borrow().is_some());
}

#[test]
fn publishes_on_every_change_number_and_stamps_the_newest_read() {
    let (live, records, _, _) = slice(T0 + 10_000);
    let seq = base_world(&records);
    push(
        &records,
        seq,
        &[set_rec(
            &hex("5e", 1),
            &hex("5", 1),
            &hex("e", 1),
            T0,
            false,
        )],
    );
    live.refresh().unwrap();
    let first = published(&live);
    assert_eq!(first.state.change_no, records.max_change_no().unwrap());
    // An exercise note: no live field moves, the stamp does.
    let mut note = fixture()["base_records"][0].clone();
    note["data"]["note"] = json!("seat at 4");
    note["changed_at_ms"] = json!(T0 + 1);
    push(&records, seq + 1, &[note]);
    live.refresh().unwrap();
    let second = published(&live);
    assert_eq!(second.state.session, first.state.session);
    assert_eq!(second.state.change_no, records.max_change_no().unwrap());
    assert!(second.state.change_no > first.state.change_no);
}

#[test]
fn a_burst_of_more_than_500_changes_publishes_once_stamped_at_the_end() {
    let (live, records, _, _) = slice(T0 + 10_000);
    let mut seq = base_world(&records);
    live.refresh().unwrap();
    let mut rx = live.tx.subscribe();
    rx.mark_unchanged();
    for chunk in 0..6 {
        let items: Vec<Value> = (0..100)
            .map(|i| {
                let n = chunk * 100 + i + 1;
                set_rec(
                    &hex("5e", n),
                    &hex("5", 1),
                    &hex("e", 1),
                    T0 + i64::from(n),
                    false,
                )
            })
            .collect();
        push(&records, seq, &items);
        seq += 100;
    }
    live.refresh().unwrap();
    assert!(rx.has_changed().unwrap());
    rx.mark_unchanged();
    assert_eq!(
        published(&live).state.change_no,
        records.max_change_no().unwrap()
    );
    assert_eq!(
        published(&live).state.session.as_ref().unwrap().last_set.id,
        hex("5e", 600)
    );
    assert!(!rx.has_changed().unwrap());
}

#[test]
fn another_db_id_reloads_from_zero() {
    let (live, records, _, db) = slice(T0 + 10_000);
    let seq = base_world(&records);
    push(
        &records,
        seq,
        &[set_rec(
            &hex("5e", 1),
            &hex("5", 1),
            &hex("e", 1),
            T0,
            false,
        )],
    );
    live.refresh().unwrap();
    let before = published(&live).state.db_id.clone();
    let new_id = crate::slices::db::test_support::new_db_id(&db);
    live.refresh().unwrap();
    let after = published(&live);
    assert_ne!(after.state.db_id, before);
    assert_eq!(after.state.db_id, new_id);
    // Read again from 0: everything is there under the new id.
    assert_eq!(
        after.state.session.as_ref().unwrap().last_set.id,
        hex("5e", 1)
    );
    assert_eq!(after.state.change_no, records.max_change_no().unwrap());
}

#[test]
fn the_text_is_at_most_1_kib_with_eight_twins() {
    let case = fixture()["state_cases"]
        .as_array()
        .unwrap()
        .iter()
        .find(|c| c["name"].as_str().unwrap().starts_with("more than 8 twins"))
        .unwrap()
        .clone();
    let index = index_of(&world(&case, case["records"].as_array().unwrap().clone()));
    let state = LiveState {
        db_id: "d".repeat(32),
        change_no: i64::from(i32::MAX),
        session: index.decide(case["now_ms"].as_i64().unwrap()),
    };
    assert_eq!(state.session.as_ref().unwrap().twins.len(), MAX_TWINS);
    let text = Published::new(state).message(T0);
    assert!(text.len() <= MAX_MESSAGE_BYTES, "{} bytes", text.len());
}

/// A clock that follows tokio's (paused) time.
struct TokioClock(tokio::time::Instant, i64);

impl Clock for TokioClock {
    fn now_ms(&self) -> i64 {
        self.1 + self.0.elapsed().as_millis() as i64
    }
}

#[tokio::test(start_paused = true)]
async fn the_end_and_a_future_set_are_published_without_a_write() {
    let db = Arc::new(Store::open_in_memory().unwrap());
    let clock = Arc::new(TokioClock(tokio::time::Instant::now(), T0 + 10_000));
    let records = Arc::new(Records::new(db, clock.clone()).unwrap());
    let seq = base_world(&records);
    // A set 2 min ahead: not a candidate yet.
    push(
        &records,
        seq,
        &[set_rec(
            &hex("5e", 1),
            &hex("5", 1),
            &hex("e", 1),
            T0 + 130_000,
            false,
        )],
    );
    let live = LiveSession::new(records.clone(), clock.clone());
    let mut rx = live.subscribe();
    rx.wait_for(Option::is_some).await.unwrap();
    assert!(rx.borrow().as_ref().unwrap().state.session.is_none());
    // At T0 + 70 s it becomes one, with no write.
    rx.wait_for(|p| p.as_ref().is_some_and(|p| p.state.session.is_some()))
        .await
        .unwrap();
    assert!(clock.now_ms() >= T0 + 70_000 && clock.now_ms() < T0 + 71_000);
    // At its end (+ the 2 h gap), the session ends, again with no write.
    rx.wait_for(|p| p.as_ref().is_some_and(|p| p.state.session.is_none()))
        .await
        .unwrap();
    assert!(clock.now_ms() >= T0 + 130_000 + 7_200_000);
}

#[test]
#[ignore = "timing: run explicitly with --release"]
fn decide_timing_on_three_years() {
    let mut index = LiveIndex::default();
    let f = fixture();
    let mut records: Vec<Value> = f["base_records"].as_array().unwrap().clone();
    records.push(settings(120));
    let day = 86_400_000;
    let mut n = 0u32;
    // About 3 years: 1 000 sessions of 20 sets, every day or so; 300 rest changes.
    for s in 0..1000u32 {
        let start = T0 - i64::from(1000 - s) * day;
        records.push(session_rec(s + 1, json!(hex("a", 1)), start, Value::Null));
        for k in 0..20 {
            n += 1;
            records.push(set_rec(
                &hex("5e", n),
                &hex("5", s + 1),
                &hex("e", 1 + k % 4),
                start + i64::from(k) * 90_000,
                false,
            ));
            if n.is_multiple_of(67) {
                records.push(json!({"id": hex("c", n), "kind": "rest_change", "changed_at_ms": start, "hidden": false,
                                    "data": {"session_id": hex("5", s + 1), "set_id": hex("5e", n), "add_ms": 60000}}));
            }
        }
    }
    let pulled_all: Vec<_> = records
        .iter()
        .enumerate()
        .map(|(i, v)| pulled(v, i as i64 + 1))
        .collect();
    index.apply(&pulled_all);
    let now = T0 - day + 20 * 90_000;
    let mut times = Vec::new();
    for i in 0..20u32 {
        let one = pulled(
            &set_rec(
                &hex("5f", i),
                &hex("5", 1000),
                &hex("e", 1),
                now + i64::from(i),
                false,
            ),
            1_000_000,
        );
        let t = Instant::now();
        index.apply(&[one]);
        let d = index.decide(now + 100);
        times.push(t.elapsed());
        assert!(d.is_some());
    }
    times.sort();
    let median = times[times.len() / 2];
    assert!(median.as_millis() <= 5, "median {median:?}");
    // The running session claims a start at 0 (an approximate clock, a hand write): the scan still stops a gap
    // before its first set, not at the start of the history.
    index.apply(&[pulled(
        &session_rec(1000, json!(hex("a", 1)), 0, Value::Null),
        1_000_001,
    )]);
    let mut times = Vec::new();
    for _ in 0..20 {
        let t = Instant::now();
        assert!(index.decide(now + 100).is_some());
        times.push(t.elapsed());
    }
    times.sort();
    let median = times[times.len() / 2];
    assert!(
        median.as_millis() <= 5,
        "median with a start at 0 {median:?}"
    );
}

// Hostile or broken data: a board push is never content-checked.

#[test]
fn a_routine_id_that_is_not_an_id_reads_as_none() {
    let e1 = hex("e", 1);
    let mut records = world(
        &json!({"gap_min": 120}),
        vec![session_rec(1, json!("x".repeat(5000)), T0, Value::Null)],
    );
    records.push(set_rec(&hex("5e", 1), &hex("5", 1), &e1, T0, false));
    let index = index_of(&records);
    let got = index.decide(T0 + 10).unwrap();
    assert_eq!(got.routine_id, None);
    let text = Published::new(LiveState {
        db_id: "d".repeat(32),
        change_no: 1,
        session: Some(got),
    })
    .message(i64::MAX);
    assert!(text.len() <= MAX_MESSAGE_BYTES, "{} bytes", text.len());
}

#[test]
fn an_oversized_state_is_cut_to_the_cap() {
    let last = LastSet {
        id: "5".repeat(32),
        exercise_id: "e".repeat(32),
        logged_at_ms: i64::MAX,
    };
    let big = LiveSessionView {
        id: "5".repeat(32),
        twins: (0..40).map(|i| format!("{i:032x}")).collect(),
        routine_id: Some("a".repeat(32)),
        variant: Some(i64::MAX),
        started_at_ms: i64::MIN,
        ends_at_ms: i64::MAX,
        last_set: last.clone(),
        rest: Some(RestView {
            set_id: "5".repeat(32),
            ends_at_ms: i64::MAX,
            total_ms: i64::MAX,
        }),
        next: Some(NextView {
            exercise_id: "e".repeat(32),
            set_no: i64::MAX,
        }),
    };
    let p = Published::new(LiveState {
        db_id: "d".repeat(32),
        change_no: i64::MAX,
        session: Some(big.clone()),
    });
    assert!(p.message(i64::MAX).len() <= MAX_MESSAGE_BYTES);
    // Twins go first; the rest of the session stays.
    let kept = p.state.session.as_ref().expect("the session stays");
    assert!(kept.twins.len() < 40);
    assert_eq!(kept.last_set, last);
    // Still too big without twins (a long id no rule let through): no session at all.
    let huge = LiveSessionView {
        id: "5".repeat(2000),
        ..big
    };
    let p = Published::new(LiveState {
        db_id: "d".repeat(32),
        change_no: 1,
        session: Some(huge),
    });
    assert!(p.state.session.is_none());
    assert!(p.message(i64::MAX).len() <= MAX_MESSAGE_BYTES);
}

#[test]
fn extreme_numbers_neither_panic_nor_wrap() {
    let e1 = hex("e", 1);
    let s1 = hex("5", 1);
    let gap = json!({"id": "f0000000000000000000000000000002", "kind": "settings", "changed_at_ms": 2, "hidden": false,
                     "data": {"session_gap_min": i64::MAX}});
    let exercise = json!({"id": e1, "kind": "exercise", "changed_at_ms": 3, "hidden": false,
                          "data": {"name": "Bench", "primary": "chest", "equipment": "barbell", "sets": i64::MAX,
                                   "rest_s": i64::MAX}});
    let session = json!({"id": s1, "kind": "session", "changed_at_ms": 0, "hidden": false,
                         "data": {"routine_id": null, "variant": i64::MAX, "started_at_ms": i64::MIN, "day": "2026-12-21",
                                  "rest": {"set_id": hex("5e", 1), "ends_at_ms": i64::MIN}}});
    let set = set_rec(&hex("5e", 1), &s1, &e1, i64::MAX - 5, false);
    let changes: Vec<Value> = (0..3)
        .map(|i| json!({"id": hex("c", i + 1), "kind": "rest_change", "changed_at_ms": 1, "hidden": false,
                        "data": {"session_id": s1, "set_id": hex("5e", 1), "add_ms": i64::MAX}}))
        .collect();
    let mut records = vec![gap, exercise, session, set];
    records.extend(changes);
    let index = index_of(&records);
    for now in [i64::MIN, 0, T0, i64::MAX - 70_000, i64::MAX] {
        let got = index.decide(now);
        let _ = index.next_candidate_at(now);
        if let Some(s) = got {
            assert!(s.ends_at_ms >= s.last_set.logged_at_ms);
            if let Some(r) = s.rest {
                assert!(r.ends_at_ms >= s.last_set.logged_at_ms && r.total_ms >= 0);
            }
            assert_eq!(s.variant, None, "a variant out of range reads as none");
        }
    }
    // In range: rest_s is cut to 600 and each add_ms to 600000, as the records rules accept them.
    let mut records = world(
        &json!({"gap_min": 120}),
        vec![session_rec(1, Value::Null, T0, Value::Null)],
    );
    records.push(json!({"id": e1, "kind": "exercise", "changed_at_ms": 3, "hidden": false,
                        "data": {"name": "Bench", "primary": "chest", "equipment": "barbell", "sets": 3, "rest_s": 9999}}));
    records.push(set_rec(&hex("5e", 1), &s1, &e1, T0, false));
    records.push(
        json!({"id": hex("c", 1), "kind": "rest_change", "changed_at_ms": 1, "hidden": false,
                        "data": {"session_id": s1, "set_id": hex("5e", 1), "add_ms": 99_999_999}}),
    );
    let got = index_of(&records).decide(T0 + 10).unwrap();
    assert_eq!(got.rest.unwrap().ends_at_ms, T0 + 600_000 + 600_000);
}
