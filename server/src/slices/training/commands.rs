//! The commands' checks and their `records.edit` plans. A pure check runs before the lock; the plan runs inside the
//! records lock and transaction, so it sees what is stored right then (two `log_set` calls never start two sessions).

use super::model::{self, Counted, RETRY_WINDOW_MS, created_id, int, text};
use super::{
    CommandError, CorrectSet, Corrected, ExerciseEdit, Fail, HiddenSaved, LogSet, Logged, Planned,
    RotationEdit, RotationSaved, RoutineEdit, Saved, SetHidden, invalid,
};
use crate::protocol::{MAX_SET_REPS, MAX_SET_WEIGHT_G, PulledRecord, WebWrite};
use crate::rules::counted::is_readable_exercise;
use crate::slices::records::RecordsView;
use serde_json::{Map, Value, json};
use std::collections::HashMap;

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

/// A retry of the call that made `stored`: within the window counted from when it was made (`made_at_ms`; a record
/// that keeps no such time gives its stored version's), and not hidden since (a hidden record answers
/// `request_id_used`, not `repeated` for something no longer shown).
fn in_window(stored: &PulledRecord, made_at_ms: i64, now_ms: i64) -> bool {
    !stored.record.hidden && now_ms - made_at_ms <= RETRY_WINDOW_MS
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
        let session_id = text(d, "session_id").unwrap_or("").to_string();
        // The call's routine, variant and day against the session the set went into: a variant counts only when this
        // call started that session (one joined ignores it), a day only when given.
        let session = view
            .get(&session_id)?
            .filter(|s| s.record.kind == "session")
            .map(|s| model::parse_session(&s));
        let started = session_id == new_session_id;
        let same_session = session.as_ref().is_some_and(|s| {
            s.routine_id == cmd.routine_id
                && (!started || s.variant == cmd.routine_id.as_ref().and(cmd.variant))
                && cmd
                    .day
                    .as_ref()
                    .is_none_or(|day| s.day.as_ref() == Some(day))
        });
        let same = stored.record.kind == "set"
            && same_session
            && text(d, "exercise_id") == Some(cmd.exercise_id.as_str())
            && int(d, "weight_g") == Some(cmd.weight_g)
            && int(d, "reps") == Some(cmd.reps);
        let made_at = int(d, "logged_at_ms").unwrap_or(stored.record.changed_at_ms);
        if !same || !in_window(&stored, made_at, now_ms) {
            return Err(used(&set_id, &stored));
        }
        return Ok(Planned {
            writes: Vec::new(),
            answer: Logged {
                started_session: started,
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
        if !same || !in_window(&stored, stored.record.changed_at_ms, now_ms) {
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

/// What a save changes: a stored record by `id`, or a new one made from `request_id`.
#[derive(Debug, Clone, Copy)]
pub(super) enum Target<'a> {
    Stored(&'a str),
    New(&'a str),
}

pub(super) fn check_target<'a>(
    id: Option<&'a str>,
    request_id: Option<&'a str>,
) -> Result<Target<'a>, CommandError> {
    match (id, request_id) {
        (Some(id), None) if model::is_record_id(id) => Ok(Target::Stored(id)),
        (Some(_), None) => Err(CommandError::NotFound),
        (None, Some(r)) => {
            check_request_id(r)?;
            Ok(Target::New(r))
        }
        _ => Err(invalid(
            "bad_request_id",
            "give id to change a stored record or request_id to make a new one, exactly one",
        )),
    }
}

/// `data` with `given` over it (an object stays an object).
fn merged(data: &Value, given: &Map<String, Value>) -> Value {
    let mut out = data.as_object().cloned().unwrap_or_default();
    for (k, v) in given {
        out.insert(k.clone(), v.clone());
    }
    Value::Object(out)
}

/// A save of `kind`: the stored record changed by `given`, or a new one (`fresh` builds its data) whose id comes from
/// the request id; a stored derived id is a repeat only when every given field equals the stored one within the
/// retry window.
#[allow(clippy::too_many_arguments)]
fn plan_save(
    view: &RecordsView<'_>,
    kind: &str,
    target: Target<'_>,
    base_change_no: i64,
    scope: &str,
    now_ms: i64,
    given: Map<String, Value>,
    fresh: impl FnOnce(&Map<String, Value>) -> Result<Value, Fail>,
    finish: impl Fn(Value) -> Result<Value, Fail>,
) -> Result<Planned<Saved>, Fail> {
    match target {
        Target::Stored(id) => {
            let Some(stored) = view.get(id)?.filter(|r| r.record.kind == kind) else {
                return Err(Fail::NotFound);
            };
            let data = finish(merged(&stored.record.data, &given))?;
            Ok(Planned {
                writes: vec![WebWrite {
                    id: id.to_string(),
                    kind: kind.to_string(),
                    hidden: stored.record.hidden,
                    data,
                    base_change_no,
                }],
                answer: Saved {
                    id: id.to_string(),
                    repeated: false,
                    change_no: stored.change_no,
                },
            })
        }
        Target::New(request_id) => {
            let id = created_id(&format!("save_{kind}/{kind}"), scope, request_id);
            let data = finish(fresh(&given)?)?;
            if let Some(stored) = view.get(&id)? {
                let same = stored.record.kind == kind
                    && given
                        .keys()
                        .all(|k| stored.record.data.get(k) == data.get(k));
                if !same || !in_window(&stored, stored.record.changed_at_ms, now_ms) {
                    return Err(used(&id, &stored));
                }
                return Ok(Planned {
                    writes: Vec::new(),
                    answer: Saved {
                        id,
                        repeated: true,
                        change_no: stored.change_no,
                    },
                });
            }
            Ok(Planned {
                writes: vec![WebWrite {
                    id: id.clone(),
                    kind: kind.to_string(),
                    hidden: false,
                    data,
                    base_change_no,
                }],
                answer: Saved {
                    id,
                    repeated: false,
                    change_no: 0,
                },
            })
        }
    }
}

fn exercise_fields(cmd: &ExerciseEdit) -> Map<String, Value> {
    let mut m = Map::new();
    let mut put = |key: &str, v: Option<Value>| {
        if let Some(v) = v {
            m.insert(key.to_string(), v);
        }
    };
    // Trimmed as the web trims a name; an empty one is the records owner's bad_value.
    put("name", cmd.name.as_ref().map(|v| json!(v.trim())));
    put("short", cmd.short.as_ref().map(|v| json!(v)));
    put("primary", cmd.primary.as_ref().map(|v| json!(v)));
    put("secondary", cmd.secondary.as_ref().map(|v| json!(v)));
    put("equipment", cmd.equipment.as_ref().map(|v| json!(v)));
    put("dumbbells", cmd.dumbbells.as_ref().map(|v| json!(v)));
    put("weight_g", cmd.weight_g.map(|v| json!(v)));
    put("sets", cmd.sets.map(|v| json!(v)));
    put("reps", cmd.reps.map(|v| json!(v)));
    put("rest_s", cmd.rest_s.map(|v| json!(v)));
    put("note", cmd.note.as_ref().map(|v| json!(v)));
    put("how", cmd.how.as_ref().map(|v| json!(v)));
    m
}

/// A new exercise needs `name`, `primary` and `equipment`; the rest take the spec's defaults.
fn new_exercise(given: &Map<String, Value>) -> Result<Value, Fail> {
    for key in ["name", "primary", "equipment"] {
        if !given.contains_key(key) {
            return Err(refuse(
                "missing_field",
                format!("a new exercise needs name, primary and equipment ({key} is missing)"),
            ));
        }
    }
    let defaults = json!({
        "secondary": [], "weight_g": 0, "sets": 3, "reps": 10, "rest_s": 90, "note": "",
        "how": null, "short": null, "dumbbells": null, "picture": null, "picture_upload": null, "handle_id": null,
    });
    Ok(merged(&defaults, given))
}

pub(super) fn plan_save_exercise(
    view: &RecordsView<'_>,
    cmd: &ExerciseEdit,
    target: Target<'_>,
    scope: &str,
    now_ms: i64,
) -> Result<Planned<Saved>, Fail> {
    plan_save(
        view,
        "exercise",
        target,
        cmd.base_change_no,
        scope,
        now_ms,
        exercise_fields(cmd),
        new_exercise,
        Ok,
    )
}

/// The stored exercises' numbers by id: what a new item of a routine starts from.
fn exercise_numbers(view: &RecordsView<'_>) -> Result<HashMap<String, Value>, Fail> {
    Ok(view
        .all_of_kind("exercise")?
        .into_iter()
        .map(|p| {
            let d = &p.record.data;
            let numbers = json!({
                "sets": int(d, "sets").unwrap_or(3),
                "reps": int(d, "reps").unwrap_or(10),
                "rest_s": int(d, "rest_s").unwrap_or(90),
            });
            (p.record.id, numbers)
        })
        .collect())
}

/// A given item merged over the stored item at its place: the stored one's keys are kept when it is the same
/// exercise (or both are the block); a new exercise item starts from the exercise's own numbers.
fn merge_item(
    given: &Value,
    stored: Option<&Value>,
    exercises: &HashMap<String, Value>,
) -> Result<Value, Fail> {
    let Some(g) = given.as_object() else {
        // Not an item: the records owner's content rules refuse it with its field.
        return Ok(given.clone());
    };
    if g.get("variant_block") == Some(&Value::Bool(true)) {
        let base = stored.filter(|s| s.get("variant_block") == Some(&Value::Bool(true)));
        return Ok(merged(base.unwrap_or(&json!({})), g));
    }
    let Some(exercise_id) = g.get("exercise_id").and_then(Value::as_str) else {
        return Ok(given.clone());
    };
    let Some(numbers) = exercises.get(exercise_id) else {
        return Err(refuse(
            "bad_exercise",
            format!("{exercise_id} names no stored exercise (list_exercises)"),
        ));
    };
    let same = stored.filter(|s| s.get("exercise_id").and_then(Value::as_str) == Some(exercise_id));
    Ok(merged(same.unwrap_or(numbers), g))
}

fn routine_fields(
    cmd: &RoutineEdit,
    stored: Option<&Value>,
    exercises: &HashMap<String, Value>,
) -> Result<Map<String, Value>, Fail> {
    let mut m = Map::new();
    if let Some(v) = &cmd.name {
        m.insert("name".into(), json!(v.trim()));
    }
    if let Some(v) = &cmd.short {
        m.insert("short".into(), json!(v));
    }
    if let Some(v) = &cmd.kind {
        m.insert("type".into(), json!(v));
    }
    if let Some(v) = &cmd.note {
        m.insert("note".into(), json!(v));
    }
    let at =
        |v: Option<&Value>, i: usize| v.and_then(Value::as_array).and_then(|a| a.get(i)).cloned();
    if let Some(items) = &cmd.items {
        let old = stored.and_then(|s| s.get("items"));
        let list = items
            .iter()
            .enumerate()
            .map(|(i, item)| merge_item(item, at(old, i).as_ref(), exercises))
            .collect::<Result<Vec<_>, _>>()?;
        m.insert("items".into(), Value::Array(list));
    }
    if let Some(variants) = &cmd.variants {
        let old = stored.and_then(|s| s.get("variants"));
        let mut lists = Vec::new();
        for (v, list) in variants.iter().enumerate() {
            let old_list = at(old, v);
            let list = list
                .iter()
                .enumerate()
                .map(|(i, item)| merge_item(item, at(old_list.as_ref(), i).as_ref(), exercises))
                .collect::<Result<Vec<_>, _>>()?;
            lists.push(Value::Array(list));
        }
        m.insert("variants".into(), Value::Array(lists));
    }
    Ok(m)
}

/// The web's `dropEmptyVariants`: empty variants go, and the block with them when none is left.
fn drop_empty_variants(mut data: Value) -> Value {
    let Some(m) = data.as_object_mut() else {
        return data;
    };
    if let Some(Value::Array(variants)) = m.get_mut("variants") {
        variants.retain(|l| l.as_array().is_none_or(|l| !l.is_empty()));
        if variants.is_empty()
            && let Some(Value::Array(items)) = m.get_mut("items")
        {
            items.retain(|i| i.get("variant_block") != Some(&Value::Bool(true)));
        }
    }
    data
}

pub(super) fn plan_save_routine(
    view: &RecordsView<'_>,
    cmd: &RoutineEdit,
    target: Target<'_>,
    scope: &str,
    now_ms: i64,
) -> Result<Planned<Saved>, Fail> {
    let exercises = exercise_numbers(view)?;
    let stored = match target {
        Target::Stored(id) => view.get(id)?.filter(|r| r.record.kind == "routine"),
        Target::New(_) => None,
    };
    let given = routine_fields(cmd, stored.as_ref().map(|s| &s.record.data), &exercises)?;
    let lists_given = cmd.items.is_some() || cmd.variants.is_some();
    plan_save(
        view,
        "routine",
        target,
        cmd.base_change_no,
        scope,
        now_ms,
        given,
        |given| {
            if !given.contains_key("name") {
                return Err(refuse("missing_field", "a new routine needs name"));
            }
            let defaults = json!({"short": null, "type": "full_body", "note": "", "items": [], "variants": []});
            Ok(merged(&defaults, given))
        },
        |data| {
            Ok(if lists_given {
                drop_empty_variants(data)
            } else {
                data
            })
        },
    )
}

pub(super) fn plan_save_rotation(
    view: &RecordsView<'_>,
    cmd: &RotationEdit,
) -> Result<Planned<RotationSaved>, Fail> {
    for id in &cmd.routine_ids {
        let routine = if model::is_record_id(id) {
            view.get(id)?
        } else {
            None
        };
        if !routine.is_some_and(|r| r.record.kind == "routine") {
            return Err(refuse(
                "bad_routine",
                format!("{id} names no routine (list_routines)"),
            ));
        }
    }
    let id = crate::ids::seed_id("rotation", "main");
    let stored = view.get(&id)?;
    let given: Map<String, Value> = [("routine_ids".to_string(), json!(cmd.routine_ids))]
        .into_iter()
        .collect();
    let (data, hidden) = match &stored {
        Some(s) => (merged(&s.record.data, &given), s.record.hidden),
        None => (Value::Object(given), false),
    };
    Ok(Planned {
        writes: vec![WebWrite {
            id: id.clone(),
            kind: "rotation".into(),
            hidden,
            data,
            base_change_no: cmd.base_change_no,
        }],
        answer: RotationSaved {
            change_no: stored.map_or(0, |s| s.change_no),
            id,
        },
    })
}
