//! The commands' checks and their `records.edit` plans. A pure check runs before the lock; the plan runs inside the
//! records lock and transaction, so it sees what is stored right then (two `log_set` calls never start two sessions).

use super::model::{self, Counted, RETRY_WINDOW_MS, created_id, int, text};
use super::{
    CommandError, CorrectSet, Corrected, Fail, HiddenSaved, LogSet, Logged, Planned, SetHidden,
    invalid,
};
use crate::protocol::{MAX_SET_REPS, MAX_SET_WEIGHT_G, PulledRecord, WebWrite};
use crate::slices::records::RecordsView;
use crate::slices::stats::is_readable_exercise;
use serde_json::{Value, json};

const HIDEABLE: [&str; 4] = ["exercise", "routine", "session", "set"];

fn refuse(code: &'static str, detail: impl Into<String>) -> Fail {
    Fail::Refuse(code, detail.into())
}

/// The derived id is stored but the call is not its retry.
fn used(id: &str, stored: &PulledRecord) -> Fail {
    refuse(
        "request_id_used",
        format!(
            "this request_id already made {id} at {}; send a new one",
            model::utc_time(stored.record.changed_at_ms)
        ),
    )
}

/// Within the retry window of the stored record.
fn in_window(stored: &PulledRecord, now_ms: i64) -> bool {
    now_ms - stored.record.changed_at_ms <= RETRY_WINDOW_MS
}

fn new_record(id: &str, kind: &str, data: Value) -> WebWrite {
    WebWrite {
        id: id.to_string(),
        kind: kind.to_string(),
        hidden: false,
        data,
        base_change_no: 0,
    }
}

fn check_request_id(request_id: &str) -> Result<(), CommandError> {
    if model::is_request_id(request_id) {
        Ok(())
    } else {
        Err(invalid(
            "bad_request_id",
            "request_id is 1-64 characters of A-Z, a-z, 0-9, _ and -",
        ))
    }
}

fn check_numbers(weight_g: i64, reps: i64) -> Result<(), CommandError> {
    if (0..=MAX_SET_WEIGHT_G as i64).contains(&weight_g)
        && (0..=MAX_SET_REPS as i64).contains(&reps)
    {
        Ok(())
    } else {
        Err(invalid("bad_set", "weight_g is 0-500000 and reps 0-100"))
    }
}

pub(super) fn check_log_set(cmd: &LogSet, now_ms: i64) -> Result<(), CommandError> {
    check_request_id(&cmd.request_id)?;
    if !model::is_record_id(&cmd.exercise_id) {
        return Err(invalid("bad_exercise", "exercise_id is 32 hex characters"));
    }
    check_numbers(cmd.weight_g, cmd.reps)?;
    if let Some(day) = &cmd.day
        && !model::day_near(day, now_ms)
    {
        return Err(invalid(
            "bad_day",
            "day is YYYY-MM-DD, today's date (one day either way); sets are logged now",
        ));
    }
    if let Some(r) = &cmd.routine_id
        && !model::is_record_id(r)
    {
        return Err(invalid("bad_routine", "routine_id is 32 hex characters"));
    }
    match (cmd.variant, &cmd.routine_id) {
        (Some(v), _) if v < 1 => Err(invalid("bad_variant", "variant counts from 1")),
        (Some(_), None) => Err(invalid("bad_variant", "a variant needs its routine_id")),
        _ => Ok(()),
    }
}

pub(super) fn plan_log_set(
    view: &RecordsView<'_>,
    cmd: &LogSet,
    scope: &str,
    now_ms: i64,
) -> Result<Planned<Logged>, Fail> {
    let set_id = created_id("log_set/set", scope, &cmd.request_id);
    let new_session_id = created_id("log_set/session", scope, &cmd.request_id);
    if let Some(stored) = view.get(&set_id)? {
        let d = &stored.record.data;
        let same = stored.record.kind == "set"
            && text(d, "exercise_id") == Some(cmd.exercise_id.as_str())
            && int(d, "weight_g") == Some(cmd.weight_g)
            && int(d, "reps") == Some(cmd.reps);
        if !same || !in_window(&stored, now_ms) {
            return Err(used(&set_id, &stored));
        }
        let session_id = text(d, "session_id").unwrap_or("").to_string();
        return Ok(Planned {
            writes: Vec::new(),
            answer: Logged {
                started_session: session_id == new_session_id,
                session_id,
                set_id,
                set_no: int(d, "set_no").unwrap_or(1),
                repeated: true,
                change_no: stored.change_no,
            },
        });
    }
    let exercise = view.get(&cmd.exercise_id)?;
    if !exercise.as_ref().is_some_and(|e| {
        e.record.kind == "exercise" && !e.record.hidden && is_readable_exercise(&e.record.data)
    }) {
        return Err(refuse(
            "bad_exercise",
            "exercise_id names no shown exercise (list_exercises)",
        ));
    }
    if let Some(rid) = &cmd.routine_id {
        let Some(routine) = view.get(rid)?.filter(|r| r.record.kind == "routine") else {
            return Err(refuse(
                "bad_routine",
                "routine_id names no routine (list_routines)",
            ));
        };
        let variants = routine
            .record
            .data
            .get("variants")
            .and_then(Value::as_array)
            .map_or(0, Vec::len) as i64;
        if let Some(v) = cmd.variant
            && v > variants
        {
            return Err(refuse(
                "bad_variant",
                format!("the routine has {variants} variants"),
            ));
        }
    }
    let exercises = view.all_of_kind("exercise")?;
    let sessions: Vec<_> = view
        .all_of_kind("session")?
        .iter()
        .map(model::parse_session)
        .collect();
    let sets: Vec<_> = view
        .all_of_kind("set")?
        .iter()
        .filter_map(model::parse_set)
        .collect();
    let settings = view.get(&crate::ids::seed_id("settings", "main"))?;
    let gap = model::session_gap_min(settings.as_ref().map(|s| &s.record.data));
    let counted = Counted::new(&exercises, &sessions, &sets);
    let running = model::running_session(&sessions, &sets, &counted, gap, now_ms);
    let mut writes = Vec::new();
    let (session_id, started) = match model::joined(running.as_ref(), cmd.routine_id.as_deref()) {
        Some(r) => {
            if let Some(day) = &cmd.day
                && r.day.as_deref() != Some(day.as_str())
            {
                return Err(refuse(
                    "bad_day",
                    format!(
                        "the running session is of {}",
                        r.day.as_deref().unwrap_or("no day")
                    ),
                ));
            }
            (r.session_id.clone(), false)
        }
        None => {
            let Some(day) = &cmd.day else {
                return Err(refuse(
                    "bad_day",
                    "no session is running: give day (today's date, YYYY-MM-DD) to start one",
                ));
            };
            writes.push(new_record(
                &new_session_id,
                "session",
                json!({
                    "routine_id": cmd.routine_id,
                    "variant": cmd.routine_id.as_ref().and(cmd.variant),
                    "started_at_ms": now_ms,
                    "day": day,
                }),
            ));
            (new_session_id, true)
        }
    };
    let set_no = model::next_set_no(&sets, &session_id, &cmd.exercise_id);
    writes.push(new_record(
        &set_id,
        "set",
        json!({
            "session_id": session_id,
            "exercise_id": cmd.exercise_id,
            "set_no": set_no,
            "weight_g": cmd.weight_g,
            "reps": cmd.reps,
            "logged_at_ms": now_ms,
        }),
    ));
    Ok(Planned {
        writes,
        answer: Logged {
            session_id,
            set_id,
            set_no,
            started_session: started,
            repeated: false,
            change_no: 0,
        },
    })
}

pub(super) fn check_correct_set(cmd: &CorrectSet) -> Result<(), CommandError> {
    check_request_id(&cmd.request_id)?;
    if !model::is_record_id(&cmd.set_id) {
        return Err(CommandError::NotFound);
    }
    check_numbers(cmd.weight_g, cmd.reps)
}

pub(super) fn plan_correct_set(
    view: &RecordsView<'_>,
    cmd: &CorrectSet,
    scope: &str,
    now_ms: i64,
) -> Result<Planned<Corrected>, Fail> {
    let new_id = created_id("correct_set/set", scope, &cmd.request_id);
    if let Some(stored) = view.get(&new_id)? {
        let d = &stored.record.data;
        let same = stored.record.kind == "set"
            && text(d, "corrects") == Some(cmd.set_id.as_str())
            && int(d, "weight_g") == Some(cmd.weight_g)
            && int(d, "reps") == Some(cmd.reps);
        if !same || !in_window(&stored, now_ms) {
            return Err(used(&new_id, &stored));
        }
        return Ok(Planned {
            writes: Vec::new(),
            answer: Corrected {
                hidden_set_id: cmd.set_id.clone(),
                set_id: new_id,
                repeated: true,
                change_no: stored.change_no,
            },
        });
    }
    let Some(old) = view.get(&cmd.set_id)?.filter(|r| r.record.kind == "set") else {
        return Err(Fail::NotFound);
    };
    if old.record.hidden {
        return Err(refuse(
            "already_hidden",
            "the set is hidden: correct the set that replaced it",
        ));
    }
    // The old set's data with the numbers and `corrects` replaced; every other key kept (the web's `correction`).
    let mut data = old.record.data.clone();
    if let Some(m) = data.as_object_mut() {
        m.insert("weight_g".into(), json!(cmd.weight_g));
        m.insert("reps".into(), json!(cmd.reps));
        m.insert("corrects".into(), json!(cmd.set_id));
    }
    let hide = WebWrite {
        id: cmd.set_id.clone(),
        kind: "set".into(),
        hidden: true,
        data: old.record.data.clone(),
        base_change_no: cmd.base_change_no,
    };
    Ok(Planned {
        writes: vec![hide, new_record(&new_id, "set", data)],
        answer: Corrected {
            hidden_set_id: cmd.set_id.clone(),
            set_id: new_id,
            repeated: false,
            change_no: 0,
        },
    })
}

pub(super) fn check_set_hidden(cmd: &SetHidden) -> Result<(), CommandError> {
    if !HIDEABLE.contains(&cmd.kind.as_str()) {
        return Err(invalid(
            "bad_kind",
            "kind is exercise, routine, session or set",
        ));
    }
    if !model::is_record_id(&cmd.id) {
        return Err(CommandError::NotFound);
    }
    Ok(())
}

pub(super) fn plan_set_hidden(
    view: &RecordsView<'_>,
    cmd: &SetHidden,
) -> Result<Planned<HiddenSaved>, Fail> {
    let Some(stored) = view.get(&cmd.id)? else {
        return Err(Fail::NotFound);
    };
    if stored.record.kind != cmd.kind {
        return Err(refuse(
            "bad_kind",
            format!("{} is a {}", cmd.id, stored.record.kind),
        ));
    }
    // Hidden is reversible; a record is never removed (R7). The same flag again is a repeated write: nothing changes.
    Ok(Planned {
        writes: vec![WebWrite {
            id: cmd.id.clone(),
            kind: cmd.kind.clone(),
            hidden: cmd.hidden,
            data: stored.record.data.clone(),
            base_change_no: cmd.base_change_no,
        }],
        answer: HiddenSaved {
            id: cmd.id.clone(),
            hidden: cmd.hidden,
            change_no: stored.change_no,
        },
    })
}
