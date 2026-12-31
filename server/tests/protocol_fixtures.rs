mod common;

use common::fixture;
use serde_json::{Value, json};
use workoutd::ids::SEED_WRITER;
use workoutd::protocol::{ChangesResponse, PushRequest, PushResponse, Record};
use workoutd::slices::records::seams::validate_push;
use workoutd::slices::records::{Version, wins};

fn push_request_fixture() -> PushRequest {
    serde_json::from_value(fixture("push-request.json")).unwrap()
}

fn round_trip<T>(name: &str)
where
    T: serde::Serialize + serde::de::DeserializeOwned + std::fmt::Debug + PartialEq,
{
    let file = fixture(name);
    let parsed: T = serde_json::from_value(file.clone()).unwrap_or_else(|e| panic!("{name}: {e}"));
    assert_eq!(serde_json::to_value(&parsed).unwrap(), file, "{name}");
}

#[test]
fn every_fixture_parses_and_round_trips() {
    for kind in [
        "exercise",
        "routine",
        "rotation",
        "settings",
        "session",
        "session-rest",
        "set",
        "set-corrects",
        "rest_change",
        "ha_settings",
        "trigger",
    ] {
        round_trip::<Record>(&format!("records/{kind}.json"));
    }
    round_trip::<PushRequest>("push-request.json");
    round_trip::<PushResponse>("push-response.json");
    round_trip::<ChangesResponse>("changes-response.json");
}

#[test]
fn conflicts_fixture_agrees_with_wins() {
    let cases = fixture("conflicts.json");
    let cases = cases.as_array().unwrap();
    assert_eq!(cases.len(), 8);
    let version = |v: &Value| -> (i64, bool, String) {
        (
            v["changed_at_ms"].as_i64().unwrap(),
            v["approx"].as_bool().unwrap(),
            v["writer"].as_str().unwrap().to_string(),
        )
    };
    for case in cases {
        let name = case["name"].as_str().unwrap();
        let (sm, sa, sw) = version(&case["stored"]);
        let (im, ia, iw) = version(&case["incoming"]);
        let stored = Version {
            changed_at_ms: sm,
            approx: sa,
            writer: &sw,
        };
        let incoming = Version {
            changed_at_ms: im,
            approx: ia,
            writer: &iw,
        };
        assert_eq!(
            wins(&incoming, &stored),
            case["incoming_wins"].as_bool().unwrap(),
            "{name}"
        );
    }
}

#[test]
fn push_fixture_is_valid() {
    assert!(validate_push(&push_request_fixture()).is_ok());
}

#[test]
fn validation_names_the_bad_record() {
    type Mutate = Box<dyn Fn(&mut PushRequest)>;
    type Expect = (u16, &'static str, Option<usize>);
    let cases: Vec<(&str, Mutate, Expect)> = vec![
        (
            "empty",
            Box::new(|r| r.records.clear()),
            (422, "empty_batch", None),
        ),
        (
            "101 records",
            Box::new(|r| {
                let first = r.records[0].clone();
                r.records = vec![first; 101];
            }),
            (413, "batch_too_large", None),
        ),
        (
            "seed writer",
            Box::new(|r| r.writer = SEED_WRITER.to_string()),
            (422, "bad_writer", None),
        ),
        (
            "bad id",
            Box::new(|r| r.records[1].id = "XYZ".into()),
            (422, "bad_id", Some(1)),
        ),
        (
            "writer mismatch",
            Box::new(|r| r.records[2].writer = "e".repeat(32)),
            (422, "writer_mismatch", Some(2)),
        ),
        (
            "seq order",
            Box::new(|r| r.records[1].seq = Some(1)),
            (422, "seq_order", Some(1)),
        ),
        (
            "seq missing",
            Box::new(|r| r.records[0].seq = None),
            (422, "bad_seq", Some(0)),
        ),
        (
            "data not an object",
            Box::new(|r| r.records[0].data = json!([1])),
            (422, "bad_data", Some(0)),
        ),
        (
            "data too large",
            Box::new(|r| r.records[0].data = json!({"note": "x".repeat(16_400)})),
            (422, "data_too_large", Some(0)),
        ),
        (
            "data too deep",
            Box::new(|r| {
                let mut v = json!(1);
                for _ in 0..17 {
                    v = json!({ "a": v });
                }
                r.records[1].data = v;
            }),
            (422, "data_too_deep", Some(1)),
        ),
        (
            "bad kind",
            Box::new(|r| r.records[0].kind = "Set".into()),
            (422, "bad_kind", Some(0)),
        ),
        (
            "negative time",
            Box::new(|r| r.records[0].changed_at_ms = -1),
            (422, "bad_time", Some(0)),
        ),
    ];
    for (name, mutate, (status, code, index)) in cases {
        let mut req = push_request_fixture();
        mutate(&mut req);
        let err = validate_push(&req).expect_err(name);
        assert_eq!(
            (err.status, err.code, err.index),
            (status, code, index),
            "{name}"
        );
    }
}
