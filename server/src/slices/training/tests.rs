//! The training slice over a seeded in-memory store (Review Focus 1–4).

use super::*;
use crate::clock::FixedClock;
use crate::slices::db::Store;
use crate::slices::db::test_support::TestWho;
use serde_json::{Value, json};

const T0: i64 = 1_798_106_400_000;
const MIN: i64 = 60_000;
const TODAY: &str = "2026-12-24";

struct Fixture {
    records: Arc<Records>,
    training: Arc<Training>,
    clock: Arc<FixedClock>,
}

fn fixture() -> Fixture {
    let db = Arc::new(Store::open_in_memory().unwrap());
    let clock = Arc::new(FixedClock::new(T0));
    let records = Arc::new(Records::new(db, clock.clone()).unwrap());
    records.apply_seed().unwrap();
    let training = Arc::new(Training::new(records.clone(), clock.clone()));
    Fixture {
        records,
        training,
        clock,
    }
}

fn bench() -> String {
    crate::ids::seed_id("exercise", "bench-press")
}

fn routine_named(f: &Fixture, name: &str) -> RoutineView {
    f.training
        .routines(true)
        .unwrap()
        .routines
        .into_iter()
        .find(|r| r.name == name)
        .unwrap()
}

fn log(request_id: &str, weight_g: i64, reps: i64) -> LogSet {
    LogSet {
        request_id: request_id.into(),
        exercise_id: bench(),
        weight_g,
        reps,
        day: Some(TODAY.into()),
        routine_id: None,
        variant: None,
    }
}

fn code(e: CommandError) -> &'static str {
    match e {
        CommandError::Invalid { code, .. } => code,
        CommandError::NotFound => "not_found",
        CommandError::Write(WriteError::Stale { .. }) => "stale",
        CommandError::Write(WriteError::Unauthorized) => "unauthorized",
        CommandError::Write(WriteError::Invalid(i)) => i.code,
        other => panic!("unexpected {other:?}"),
    }
}

#[test]
fn bench_is_a_seed_exercise() {
    let f = fixture();
    let all = f.training.exercises(false).unwrap();
    assert_eq!(all.len(), 15);
    assert!(
        all.iter()
            .any(|e| e.id == bench() && e.name == "Bench press")
    );
}

#[test]
fn log_set_starts_then_joins_a_session() {
    let f = fixture();
    let who = TestWho::live();
    let first = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    assert!(first.started_session);
    assert!(!first.repeated);
    assert_eq!(first.set_no, 1);
    assert!(first.change_no > 0);
    f.clock.advance(3 * MIN);
    let mut second = log("two", 60_000, 7);
    second.day = None;
    let second = f.training.log_set(&who, second).unwrap();
    assert!(!second.started_session);
    assert_eq!(second.session_id, first.session_id);
    assert_eq!(second.set_no, 2);
    // A joined call's variant is ignored; its routine must match, so here none.
    let detail = f.training.session(&first.session_id).unwrap();
    assert_eq!(detail.sets.len(), 2);
    assert!(detail.session.running);
    assert_eq!(detail.session.day.as_deref(), Some(TODAY));
    assert_eq!(detail.session.started_at_ms, Some(T0));
    assert_eq!(detail.sets[1].logged_at_ms, T0 + 3 * MIN);
}

#[test]
fn a_joined_call_ignores_its_variant_and_checks_its_day() {
    let f = fixture();
    let who = TestWho::live();
    let a = routine_named(&f, "Routine A");
    let mut first = log("one", 1000, 5);
    first.routine_id = Some(a.id.clone());
    first.variant = Some(1);
    let first = f.training.log_set(&who, first).unwrap();
    let mut joined = log("two", 1000, 5);
    joined.routine_id = Some(a.id.clone());
    joined.variant = Some(2);
    let joined = f.training.log_set(&who, joined).unwrap();
    assert_eq!(joined.session_id, first.session_id);
    let s = f.training.session(&first.session_id).unwrap().session;
    assert_eq!(s.variant, Some(1));
    let mut other_day = log("three", 1000, 5);
    other_day.routine_id = Some(a.id.clone());
    other_day.day = Some("2026-12-25".into());
    assert_eq!(
        code(f.training.log_set(&who, other_day).unwrap_err()),
        "bad_day"
    );
    // Another routine starts a new session.
    let b = routine_named(&f, "Routine B");
    let mut other = log("four", 1000, 5);
    other.routine_id = Some(b.id.clone());
    let other = f.training.log_set(&who, other).unwrap();
    assert!(other.started_session);
    assert_ne!(other.session_id, first.session_id);
}

#[test]
fn log_set_checks_its_input() {
    let f = fixture();
    let who = TestWho::live();
    let a = routine_named(&f, "Routine A");
    let cases: Vec<(LogSet, &str)> = vec![
        (log("bad id!", 1000, 5), "bad_request_id"),
        (log("x", -1, 5), "bad_set"),
        (log("x", 500_001, 5), "bad_set"),
        (log("x", 1000, 101), "bad_set"),
        (
            LogSet {
                exercise_id: "nope".into(),
                ..log("x", 1000, 5)
            },
            "bad_exercise",
        ),
        (
            LogSet {
                exercise_id: "f".repeat(32),
                ..log("x", 1000, 5)
            },
            "bad_exercise",
        ),
        (
            LogSet {
                day: None,
                ..log("x", 1000, 5)
            },
            "bad_day",
        ),
        (
            LogSet {
                day: Some("2026-12-20".into()),
                ..log("x", 1000, 5)
            },
            "bad_day",
        ),
        (
            LogSet {
                day: Some("tomorrow".into()),
                ..log("x", 1000, 5)
            },
            "bad_day",
        ),
        (
            LogSet {
                routine_id: Some("f".repeat(32)),
                ..log("x", 1000, 5)
            },
            "bad_routine",
        ),
        (
            LogSet {
                variant: Some(1),
                ..log("x", 1000, 5)
            },
            "bad_variant",
        ),
        (
            LogSet {
                routine_id: Some(a.id.clone()),
                variant: Some(a.variants.len() as i64 + 1),
                ..log("x", 1000, 5)
            },
            "bad_variant",
        ),
    ];
    let before = f.records.count().unwrap();
    for (cmd, expected) in cases {
        let what = format!("{cmd:?}");
        assert_eq!(
            code(f.training.log_set(&who, cmd).unwrap_err()),
            expected,
            "{what}"
        );
    }
    assert_eq!(f.records.count().unwrap(), before);
    // A hidden exercise takes no set either.
    let bench_now = f.training.exercises(false).unwrap();
    let b = bench_now.iter().find(|e| e.id == bench()).unwrap();
    f.training
        .set_hidden(
            &who,
            SetHidden {
                kind: "exercise".into(),
                id: bench(),
                hidden: true,
                base_change_no: b.change_no,
            },
        )
        .unwrap();
    assert_eq!(
        code(f.training.log_set(&who, log("x", 1000, 5)).unwrap_err()),
        "bad_exercise"
    );
}

#[test]
fn a_retried_log_set_stores_one_set() {
    let f = fixture();
    let who = TestWho::live();
    let before = f.records.count().unwrap();
    let first = f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    assert_eq!(f.records.count().unwrap(), before + 2);
    f.clock.advance(MIN);
    let again = f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    assert!(again.repeated);
    assert!(again.started_session);
    assert_eq!(
        (
            &again.session_id,
            &again.set_id,
            again.set_no,
            again.change_no
        ),
        (
            &first.session_id,
            &first.set_id,
            first.set_no,
            first.change_no
        )
    );
    assert_eq!(f.records.count().unwrap(), before + 2);
}

#[test]
fn a_reused_request_id_with_other_numbers_is_refused() {
    let f = fixture();
    let who = TestWho::live();
    f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    let before = f.records.count().unwrap();
    let e = f
        .training
        .log_set(&who, log("bench-1", 60_000, 6))
        .unwrap_err();
    match e {
        CommandError::Invalid { code, detail } => {
            assert_eq!(code, "request_id_used");
            assert!(detail.contains("send a new one"), "{detail}");
            assert!(detail.contains("2026-12-24 10:00:00 UTC"), "{detail}");
        }
        other => panic!("{other:?}"),
    }
    assert_eq!(f.records.count().unwrap(), before);
}

#[test]
fn a_request_id_reused_after_the_window_is_refused() {
    let f = fixture();
    let who = TestWho::live();
    f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    let before = f.records.count().unwrap();
    f.clock.advance(16 * MIN);
    let e = f
        .training
        .log_set(&who, log("bench-1", 60_000, 8))
        .unwrap_err();
    assert_eq!(code(e), "request_id_used");
    assert_eq!(f.records.count().unwrap(), before);
    // Just inside the window it is still a retry.
    f.clock.set(T0 + RETRY_WINDOW_MS);
    assert!(
        f.training
            .log_set(&who, log("bench-1", 60_000, 8))
            .unwrap()
            .repeated
    );
}

#[test]
fn the_same_request_id_from_another_credential_is_another_set() {
    let f = fixture();
    let a = f
        .training
        .log_set(&TestWho::live(), log("bench-1", 60_000, 8))
        .unwrap();
    // `TestWho` always has the scope `test:1`: a request id is per credential, so the same scope repeats.
    assert!(
        f.training
            .log_set(&TestWho::live(), log("bench-1", 60_000, 8))
            .unwrap()
            .repeated
    );
    assert_eq!(
        a.set_id,
        model::created_id("log_set/set", "test:1", "bench-1")
    );
    assert_ne!(
        a.set_id,
        model::created_id("log_set/set", "mcp:1", "bench-1")
    );
}

#[test]
fn correct_set_with_a_used_request_id_on_another_set_is_refused() {
    let f = fixture();
    let who = TestWho::live();
    let one = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    let two = f.training.log_set(&who, log("two", 60_000, 8)).unwrap();
    let fix = |set: &Logged, reps| CorrectSet {
        request_id: "fix-1".into(),
        set_id: set.set_id.clone(),
        base_change_no: set.change_no,
        weight_g: 60_000,
        reps,
    };
    let done = f.training.correct_set(&who, fix(&one, 7)).unwrap();
    assert!(!done.repeated);
    // A retry is a repeat; the same id on the other set, or other numbers, is not.
    let again = f.training.correct_set(&who, fix(&one, 7)).unwrap();
    assert!(again.repeated);
    assert_eq!(again.set_id, done.set_id);
    let before = f.records.count().unwrap();
    assert_eq!(
        code(f.training.correct_set(&who, fix(&two, 7)).unwrap_err()),
        "request_id_used"
    );
    assert_eq!(
        code(f.training.correct_set(&who, fix(&one, 6)).unwrap_err()),
        "request_id_used"
    );
    assert_eq!(f.records.count().unwrap(), before);
}

#[test]
fn two_log_sets_at_once_start_one_session() {
    let f = fixture();
    let who = Arc::new(TestWho::live());
    let barrier = Arc::new(std::sync::Barrier::new(2));
    let handles: Vec<_> = ["a", "b"]
        .into_iter()
        .map(|id| {
            let (training, who, barrier) = (f.training.clone(), who.clone(), barrier.clone());
            std::thread::spawn(move || {
                barrier.wait();
                training.log_set(&*who, log(id, 1000, 5)).unwrap()
            })
        })
        .collect();
    let done: Vec<Logged> = handles.into_iter().map(|h| h.join().unwrap()).collect();
    assert_eq!(done[0].session_id, done[1].session_id);
    assert_eq!(done.iter().filter(|d| d.started_session).count(), 1);
    let mut nos: Vec<i64> = done.iter().map(|d| d.set_no).collect();
    nos.sort();
    assert_eq!(nos, [1, 2]);
    let sessions = f.training.sessions(&SessionQuery::default()).unwrap();
    assert_eq!(sessions.len(), 1);
    assert_eq!(sessions[0].set_count, 2);
}

#[test]
fn correct_set_keeps_the_old_sets_keys() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    // An old set with a key this server does not know (as a newer board might write it).
    let old_id = crate::ids::random_hex(16);
    let old = WebWrite {
        id: old_id.clone(),
        kind: "set".into(),
        hidden: false,
        data: json!({"session_id": logged.session_id, "exercise_id": bench(), "set_no": 2,
                     "weight_g": 50_000, "reps": 8, "logged_at_ms": T0 + 1, "x_extra": 1}),
        base_change_no: 0,
    };
    let reply = f.records.edit(&who, move |_| Ok(vec![old])).unwrap();
    let base = reply.records[0].change_no;
    f.clock.advance(MIN);
    let done = f
        .training
        .correct_set(
            &who,
            CorrectSet {
                request_id: "fix".into(),
                set_id: old_id.clone(),
                base_change_no: base,
                weight_g: 55_000,
                reps: 6,
            },
        )
        .unwrap();
    assert_eq!(done.hidden_set_id, old_id);
    let new = f.records.get(&done.set_id).unwrap().unwrap();
    assert_eq!(
        new.record.data,
        json!({"session_id": logged.session_id, "exercise_id": bench(), "set_no": 2,
               "weight_g": 55_000, "reps": 6, "logged_at_ms": T0 + 1, "x_extra": 1, "corrects": old_id})
    );
    assert_eq!(done.change_no, new.change_no);
    let old = f.records.get(&old_id).unwrap().unwrap();
    assert!(old.record.hidden);
    assert_eq!(old.record.data["weight_g"], 50_000);
    // A hidden set is corrected no more.
    let e = f
        .training
        .correct_set(
            &who,
            CorrectSet {
                request_id: "fix-again".into(),
                set_id: old_id,
                base_change_no: old.change_no,
                weight_g: 1,
                reps: 1,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "already_hidden");
}

#[test]
fn correct_set_on_a_stale_base_is_stale() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    let before = f.records.count().unwrap();
    let e = f
        .training
        .correct_set(
            &who,
            CorrectSet {
                request_id: "fix".into(),
                set_id: logged.set_id.clone(),
                base_change_no: logged.change_no - 1,
                weight_g: 1,
                reps: 1,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "stale");
    assert_eq!(f.records.count().unwrap(), before);
    assert!(
        !f.records
            .get(&logged.set_id)
            .unwrap()
            .unwrap()
            .record
            .hidden
    );
    let e = f
        .training
        .correct_set(
            &who,
            CorrectSet {
                request_id: "fix".into(),
                set_id: "f".repeat(32),
                base_change_no: 1,
                weight_g: 1,
                reps: 1,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "not_found");
}

#[test]
fn set_hidden_shows_again() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    let hide = |hidden, base| SetHidden {
        kind: "session".into(),
        id: logged.session_id.clone(),
        hidden,
        base_change_no: base,
    };
    let session = f.records.get(&logged.session_id).unwrap().unwrap();
    let hidden = f
        .training
        .set_hidden(&who, hide(true, session.change_no))
        .unwrap();
    assert!(hidden.hidden);
    assert!(hidden.change_no > session.change_no);
    assert!(
        f.records
            .get(&logged.session_id)
            .unwrap()
            .unwrap()
            .record
            .hidden
    );
    let shown = f
        .training
        .set_hidden(&who, hide(false, hidden.change_no))
        .unwrap();
    assert!(!shown.hidden);
    assert!(
        !f.records
            .get(&logged.session_id)
            .unwrap()
            .unwrap()
            .record
            .hidden
    );
    // Another kind than stored, or one that cannot be hidden.
    let e = f
        .training
        .set_hidden(
            &who,
            SetHidden {
                kind: "set".into(),
                ..hide(true, shown.change_no)
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "bad_kind");
    let e = f
        .training
        .set_hidden(
            &who,
            SetHidden {
                kind: "settings".into(),
                ..hide(true, shown.change_no)
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "bad_kind");
    let e = f.training.set_hidden(&who, hide(true, 1)).unwrap_err();
    assert_eq!(code(e), "stale");
}

#[test]
fn a_write_after_the_token_was_removed_stores_nothing() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    who.end();
    let before = f.records.count().unwrap();
    let max = f.records.max_change_no().unwrap();
    assert_eq!(
        code(f.training.log_set(&who, log("two", 1, 1)).unwrap_err()),
        "unauthorized"
    );
    let fix = CorrectSet {
        request_id: "fix".into(),
        set_id: logged.set_id.clone(),
        base_change_no: logged.change_no,
        weight_g: 1,
        reps: 1,
    };
    assert_eq!(
        code(f.training.correct_set(&who, fix).unwrap_err()),
        "unauthorized"
    );
    // Even a retry of a stored call answers nothing to an ended credential.
    assert_eq!(
        code(f.training.log_set(&who, log("one", 60_000, 8)).unwrap_err()),
        "unauthorized"
    );
    assert_eq!(f.records.count().unwrap(), before);
    assert_eq!(f.records.max_change_no().unwrap(), max);
}

#[test]
fn views_carry_change_no() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("one", 60_000, 8)).unwrap();
    let stored = |id: &str| f.records.get(id).unwrap().unwrap().change_no;
    for e in f.training.exercises(true).unwrap() {
        assert_eq!(e.change_no, stored(&e.id), "{}", e.name);
    }
    let routines = f.training.routines(true).unwrap();
    assert_eq!(routines.routines.len(), 2);
    for r in &routines.routines {
        assert_eq!(r.change_no, stored(&r.id));
        assert!(r.items.iter().any(|i| matches!(i, ItemView::Block { .. })));
        assert!(r.items.iter().all(|i| match i {
            ItemView::Exercise { exercise_name, .. } => exercise_name.is_some(),
            ItemView::Block { variant_block } => *variant_block,
        }));
    }
    let rotation = routines.rotation.unwrap();
    assert_eq!(rotation.change_no, stored(&rotation.id));
    assert_eq!(rotation.routine_ids.len(), 2);
    let detail = f.training.session(&logged.session_id).unwrap();
    assert_eq!(detail.session.change_no, stored(&logged.session_id));
    assert_eq!(detail.sets[0].change_no, stored(&logged.set_id));
    assert_eq!(detail.sets[0].exercise_name.as_deref(), Some("Bench press"));
    let settings = f.training.settings().unwrap();
    assert_eq!(
        settings.change_no,
        stored(&crate::ids::seed_id("settings", "main"))
    );
    assert_eq!(settings.session_gap_min, 120);
}

#[test]
fn sessions_are_newest_first_and_mark_the_running_one() {
    let f = fixture();
    let who = TestWho::live();
    let old = f.training.log_set(&who, log("old", 1000, 5)).unwrap();
    f.clock.advance(150 * MIN);
    let mut late = log("new", 1000, 5);
    late.day = Some("2026-12-24".into());
    let new = f.training.log_set(&who, late).unwrap();
    assert!(new.started_session);
    assert_ne!(new.session_id, old.session_id);
    let list = f.training.sessions(&SessionQuery::default()).unwrap();
    let ids: Vec<&str> = list.iter().map(|s| s.id.as_str()).collect();
    assert_eq!(ids, [new.session_id.as_str(), old.session_id.as_str()]);
    assert!(list[0].running);
    assert!(!list[1].running);
    let one = f
        .training
        .sessions(&SessionQuery {
            limit: Some(1),
            ..Default::default()
        })
        .unwrap();
    assert_eq!(one.len(), 1);
    let none = f
        .training
        .sessions(&SessionQuery {
            from_day: Some("2026-12-25".into()),
            ..Default::default()
        })
        .unwrap();
    assert!(none.is_empty());
    for (q, expected) in [
        (
            SessionQuery {
                limit: Some(0),
                ..Default::default()
            },
            "bad_limit",
        ),
        (
            SessionQuery {
                limit: Some(101),
                ..Default::default()
            },
            "bad_limit",
        ),
        (
            SessionQuery {
                to_day: Some("soon".into()),
                ..Default::default()
            },
            "bad_day",
        ),
    ] {
        assert_eq!(code(f.training.sessions(&q).unwrap_err()), expected);
    }
    assert!(matches!(
        f.training.session(&"f".repeat(32)),
        Err(CommandError::NotFound)
    ));
}

fn new_exercise(request_id: &str, name: &str) -> ExerciseEdit {
    ExerciseEdit {
        request_id: Some(request_id.into()),
        name: Some(name.into()),
        primary: Some("chest".into()),
        equipment: Some("dumbbell".into()),
        ..Default::default()
    }
}

#[test]
fn save_exercise_makes_a_new_one_with_defaults() {
    let f = fixture();
    let who = TestWho::live();
    let saved = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "Cable fly"))
        .unwrap();
    assert!(!saved.repeated);
    let stored = f.records.get(&saved.id).unwrap().unwrap();
    assert_eq!(saved.change_no, stored.change_no);
    assert_eq!(
        saved.id,
        model::created_id("save_exercise/exercise", "test:1", "fly-1")
    );
    assert_eq!(
        stored.record.data,
        json!({"name": "Cable fly", "primary": "chest", "equipment": "dumbbell", "secondary": [],
               "weight_g": 0, "sets": 3, "reps": 10, "rest_s": 90, "note": "", "how": null, "short": null,
               "dumbbells": null, "picture": null, "picture_upload": null, "handle_id": null})
    );
    for missing in ["name", "primary", "equipment"] {
        let mut cmd = new_exercise("fly-2", "Fly");
        match missing {
            "name" => cmd.name = None,
            "primary" => cmd.primary = None,
            _ => cmd.equipment = None,
        }
        assert_eq!(
            code(f.training.save_exercise(&who, cmd).unwrap_err()),
            "missing_field"
        );
    }
    // Exactly one of id and request_id.
    let both = ExerciseEdit {
        id: Some(bench()),
        ..new_exercise("x", "X")
    };
    assert_eq!(
        code(f.training.save_exercise(&who, both).unwrap_err()),
        "bad_request_id"
    );
    let neither = ExerciseEdit {
        request_id: None,
        ..new_exercise("x", "X")
    };
    assert_eq!(
        code(f.training.save_exercise(&who, neither).unwrap_err()),
        "bad_request_id"
    );
}

#[test]
fn a_retried_new_exercise_is_made_once() {
    let f = fixture();
    let who = TestWho::live();
    let first = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "Cable fly"))
        .unwrap();
    let before = f.records.count().unwrap();
    f.clock.advance(MIN);
    let again = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "Cable fly"))
        .unwrap();
    assert!(again.repeated);
    assert_eq!((again.id, again.change_no), (first.id, first.change_no));
    assert_eq!(f.records.count().unwrap(), before);
}

#[test]
fn a_reused_request_id_for_another_exercise_is_refused() {
    let f = fixture();
    let who = TestWho::live();
    f.training
        .save_exercise(&who, new_exercise("fly-1", "Cable fly"))
        .unwrap();
    let e = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "Pec deck"))
        .unwrap_err();
    assert_eq!(code(e), "request_id_used");
}

#[test]
fn save_exercise_patches_and_keeps_unknown_keys() {
    let f = fixture();
    let who = TestWho::live();
    let saved = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "Cable fly"))
        .unwrap();
    // A key this server does not know, as a newer board might write it.
    let mut data = f.records.get(&saved.id).unwrap().unwrap().record.data;
    data["x_board"] = json!({"k": 1});
    let id = saved.id.clone();
    let base = saved.change_no;
    let reply = f
        .records
        .edit(&who, move |_| {
            Ok(vec![WebWrite {
                id,
                kind: "exercise".into(),
                hidden: false,
                data,
                base_change_no: base,
            }])
        })
        .unwrap();
    let base = reply.records[0].change_no;
    let patch = ExerciseEdit {
        id: Some(saved.id.clone()),
        base_change_no: base,
        sets: Some(4),
        how: Some(None),
        short: Some(Some("FLY".into())),
        ..Default::default()
    };
    let done = f.training.save_exercise(&who, patch).unwrap();
    assert!(done.change_no > base);
    let d = f.records.get(&saved.id).unwrap().unwrap().record.data;
    assert_eq!(d["sets"], 4);
    assert_eq!(d["short"], "FLY");
    assert_eq!(d["how"], Value::Null);
    assert_eq!(d["name"], "Cable fly");
    assert_eq!(d["x_board"], json!({"k": 1}));
    // No such exercise.
    let none = ExerciseEdit {
        id: Some("f".repeat(32)),
        base_change_no: 1,
        ..Default::default()
    };
    assert_eq!(
        code(f.training.save_exercise(&who, none).unwrap_err()),
        "not_found"
    );
}

#[test]
fn save_exercise_bad_text_comes_from_the_records_owner() {
    let f = fixture();
    let who = TestWho::live();
    let e = f
        .training
        .save_exercise(&who, new_exercise("x", "Bench\u{0000}"))
        .unwrap_err();
    match e {
        CommandError::Write(WriteError::Invalid(i)) => {
            assert_eq!(i.code, "bad_text");
            assert_eq!(i.field.as_deref(), Some("name"));
        }
        other => panic!("{other:?}"),
    }
}

fn item(exercise_id: &str) -> Value {
    json!({"exercise_id": exercise_id})
}

#[test]
fn save_routine_checks_items() {
    let f = fixture();
    let who = TestWho::live();
    let new = |items: Vec<Value>, variants: Vec<Vec<Value>>| RoutineEdit {
        request_id: Some("r-1".into()),
        name: Some("Routine C".into()),
        items: Some(items),
        variants: Some(variants),
        ..Default::default()
    };
    let e = f
        .training
        .save_routine(&who, new(vec![item(&"f".repeat(32))], vec![]))
        .unwrap_err();
    assert_eq!(code(e), "bad_exercise");
    // A new item starts from the exercise's numbers; empty variants go, and the block with them.
    let saved = f
        .training
        .save_routine(
            &who,
            new(
                vec![item(&bench()), json!({"variant_block": true})],
                vec![vec![]],
            ),
        )
        .unwrap();
    let d = f.records.get(&saved.id).unwrap().unwrap().record.data;
    assert_eq!(
        d,
        json!({"name": "Routine C", "short": null, "type": "full_body", "note": "",
               "items": [{"exercise_id": bench(), "sets": 3, "reps": 10, "rest_s": 90}], "variants": []})
    );
    let missing = RoutineEdit {
        request_id: Some("r-2".into()),
        ..Default::default()
    };
    assert_eq!(
        code(f.training.save_routine(&who, missing).unwrap_err()),
        "missing_field"
    );
}

#[test]
fn save_routine_keeps_an_items_unknown_keys() {
    let f = fixture();
    let who = TestWho::live();
    let a = routine_named(&f, "Routine A");
    let mut data = f.records.get(&a.id).unwrap().unwrap().record.data;
    data["items"][0]["x_board"] = json!(7);
    let first = data["items"][0]["exercise_id"]
        .as_str()
        .unwrap()
        .to_string();
    let second = data["items"][1]["exercise_id"]
        .as_str()
        .unwrap()
        .to_string();
    let (id, base) = (a.id.clone(), a.change_no);
    let reply = f
        .records
        .edit(&who, move |_| {
            Ok(vec![WebWrite {
                id,
                kind: "routine".into(),
                hidden: false,
                data,
                base_change_no: base,
            }])
        })
        .unwrap();
    let base = reply.records[0].change_no;
    let mut items: Vec<Value> = f.records.get(&a.id).unwrap().unwrap().record.data["items"]
        .as_array()
        .unwrap()
        .iter()
        .map(|i| match i.get("exercise_id") {
            Some(e) => json!({"exercise_id": e}),
            None => i.clone(),
        })
        .collect();
    items[0]["sets"] = json!(5);
    // Item 1 now names the first exercise: it does not take item 1's stored keys.
    items[1] = json!({"exercise_id": first});
    let saved = f
        .training
        .save_routine(
            &who,
            RoutineEdit {
                id: Some(a.id.clone()),
                base_change_no: base,
                items: Some(items),
                ..Default::default()
            },
        )
        .unwrap();
    let d = f.records.get(&saved.id).unwrap().unwrap().record.data;
    assert_eq!(d["items"][0]["x_board"], 7);
    assert_eq!(d["items"][0]["sets"], 5);
    assert_ne!(d["items"][1]["exercise_id"], json!(second));
    assert!(d["items"][1].get("x_board").is_none());
    // Variants untouched.
    assert_eq!(
        d["variants"],
        f.records.get(&a.id).unwrap().unwrap().record.data["variants"]
    );
}

#[test]
fn save_rotation_names_stored_routines_once() {
    let f = fixture();
    let who = TestWho::live();
    let routines = f.training.routines(false).unwrap();
    let rotation = routines.rotation.unwrap();
    let ids: Vec<String> = routines
        .routines
        .iter()
        .map(|r| r.id.clone())
        .rev()
        .collect();
    let saved = f
        .training
        .save_rotation(
            &who,
            RotationEdit {
                routine_ids: ids.clone(),
                base_change_no: rotation.change_no,
            },
        )
        .unwrap();
    assert_eq!(saved.id, rotation.id);
    let after = f.training.routines(false).unwrap().rotation.unwrap();
    assert_eq!(after.routine_ids, ids);
    assert_eq!(after.change_no, saved.change_no);
    let e = f
        .training
        .save_rotation(
            &who,
            RotationEdit {
                routine_ids: vec!["f".repeat(32)],
                base_change_no: saved.change_no,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "bad_routine");
    // A routine twice: the records owner's content rule.
    let e = f
        .training
        .save_rotation(
            &who,
            RotationEdit {
                routine_ids: vec![ids[0].clone(), ids[0].clone()],
                base_change_no: saved.change_no,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "bad_value");
}

#[test]
fn a_stale_save_is_stale() {
    let f = fixture();
    let who = TestWho::live();
    let b = f
        .training
        .exercises(false)
        .unwrap()
        .into_iter()
        .find(|e| e.id == bench())
        .unwrap();
    let edit = |base| ExerciseEdit {
        id: Some(bench()),
        base_change_no: base,
        note: Some("seat 4".into()),
        ..Default::default()
    };
    assert_eq!(
        code(
            f.training
                .save_exercise(&who, edit(b.change_no - 1))
                .unwrap_err()
        ),
        "stale"
    );
    let rotation = f.training.routines(false).unwrap().rotation.unwrap();
    let reversed: Vec<String> = rotation.routine_ids.iter().rev().cloned().collect();
    let e = f
        .training
        .save_rotation(
            &who,
            RotationEdit {
                routine_ids: reversed,
                base_change_no: rotation.change_no + 5,
            },
        )
        .unwrap_err();
    assert_eq!(code(e), "stale");
    // The same ids again are a repeated write: answered, whatever the base.
    let same = f
        .training
        .save_rotation(
            &who,
            RotationEdit {
                routine_ids: rotation.routine_ids.clone(),
                base_change_no: rotation.change_no + 5,
            },
        )
        .unwrap();
    assert_eq!(same.change_no, rotation.change_no);
    let fresh = ExerciseEdit {
        base_change_no: 3,
        ..new_exercise("n-1", "New")
    };
    assert_eq!(
        code(f.training.save_exercise(&who, fresh).unwrap_err()),
        "stale"
    );
}

#[test]
fn edits_of_seed_records_keep_their_ids() {
    let f = fixture();
    let who = TestWho::live();
    let b = f
        .training
        .exercises(false)
        .unwrap()
        .into_iter()
        .find(|e| e.id == bench())
        .unwrap();
    let saved = f
        .training
        .save_exercise(
            &who,
            ExerciseEdit {
                id: Some(bench()),
                base_change_no: b.change_no,
                note: Some("seat 4\\nback 2".into()),
                ..Default::default()
            },
        )
        .unwrap();
    assert_eq!(saved.id, bench());
    let a = routine_named(&f, "Routine A");
    let saved = f
        .training
        .save_routine(
            &who,
            RoutineEdit {
                id: Some(a.id.clone()),
                base_change_no: a.change_no,
                name: Some("Routine A1".into()),
                ..Default::default()
            },
        )
        .unwrap();
    assert_eq!(saved.id, a.id);
    assert_eq!(routine_named(&f, "Routine A1").id, a.id);
}

#[test]
fn a_retry_with_another_routine_variant_or_day_is_request_id_used() {
    let f = fixture();
    let who = TestWho::live();
    f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    let before = f.records.count().unwrap();
    let a = routine_named(&f, "Routine A");
    let other_routine = LogSet {
        routine_id: Some(a.id.clone()),
        ..log("bench-1", 60_000, 8)
    };
    assert_eq!(
        code(f.training.log_set(&who, other_routine).unwrap_err()),
        "request_id_used"
    );
    let other_day = LogSet {
        day: Some("2026-12-25".into()),
        ..log("bench-1", 60_000, 8)
    };
    assert_eq!(
        code(f.training.log_set(&who, other_day).unwrap_err()),
        "request_id_used"
    );
    // No day given: the set's session is what counts, and it matches.
    let no_day = LogSet {
        day: None,
        ..log("bench-1", 60_000, 8)
    };
    assert!(f.training.log_set(&who, no_day).unwrap().repeated);
    assert_eq!(f.records.count().unwrap(), before);

    // A session this call started with variant 1: the same call with variant 2 is not its retry.
    let b = routine_named(&f, "Routine B");
    f.clock.advance(3 * 60 * MIN);
    let v1 = LogSet {
        routine_id: Some(b.id.clone()),
        variant: Some(1),
        ..log("bench-2", 60_000, 8)
    };
    assert!(
        f.training
            .log_set(&who, v1.clone())
            .unwrap()
            .started_session
    );
    assert!(f.training.log_set(&who, v1.clone()).unwrap().repeated);
    let v2 = LogSet {
        variant: Some(2),
        ..v1
    };
    assert_eq!(
        code(f.training.log_set(&who, v2).unwrap_err()),
        "request_id_used"
    );
}

#[test]
fn the_retry_window_counts_from_the_logging_and_a_hidden_set_is_no_retry() {
    let f = fixture();
    let who = TestWho::live();
    let logged = f.training.log_set(&who, log("bench-1", 60_000, 8)).unwrap();
    let hide = |hidden: bool, base: i64| SetHidden {
        kind: "set".into(),
        id: logged.set_id.clone(),
        hidden,
        base_change_no: base,
    };
    // Hidden and shown again late in the window: the stored version is newer, the logging is not.
    f.clock.advance(5 * MIN);
    let hidden = f
        .training
        .set_hidden(&who, hide(true, logged.change_no))
        .unwrap();
    assert_eq!(
        code(
            f.training
                .log_set(&who, log("bench-1", 60_000, 8))
                .unwrap_err()
        ),
        "request_id_used"
    );
    f.clock.advance(9 * MIN);
    f.training
        .set_hidden(&who, hide(false, hidden.change_no))
        .unwrap();
    assert!(
        f.training
            .log_set(&who, log("bench-1", 60_000, 8))
            .unwrap()
            .repeated
    );
    f.clock.advance(2 * MIN);
    assert_eq!(
        code(
            f.training
                .log_set(&who, log("bench-1", 60_000, 8))
                .unwrap_err()
        ),
        "request_id_used"
    );
}

#[test]
fn names_are_trimmed_and_an_empty_one_is_refused() {
    let f = fixture();
    let who = TestWho::live();
    let saved = f
        .training
        .save_exercise(&who, new_exercise("fly-1", "  Cable fly \t"))
        .unwrap();
    let stored = f.records.get(&saved.id).unwrap().unwrap();
    assert_eq!(stored.record.data["name"], "Cable fly");
    // The retry with the same untrimmed name is the same call.
    assert!(
        f.training
            .save_exercise(&who, new_exercise("fly-1", "  Cable fly \t"))
            .unwrap()
            .repeated
    );
    match f
        .training
        .save_exercise(&who, new_exercise("fly-2", "   "))
        .unwrap_err()
    {
        CommandError::Write(WriteError::Invalid(i)) => {
            assert_eq!((i.code, i.field.as_deref()), ("bad_value", Some("name")));
        }
        other => panic!("{other:?}"),
    }
    let routine = RoutineEdit {
        request_id: Some("r-1".into()),
        name: Some(" Upper day ".into()),
        ..Default::default()
    };
    let saved = f.training.save_routine(&who, routine).unwrap();
    let stored = f.records.get(&saved.id).unwrap().unwrap();
    assert_eq!(stored.record.data["name"], "Upper day");
}
