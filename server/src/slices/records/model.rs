//! The pure rules of the records owner: the shape checks of a pushed batch and of a web write (R5, R10, W6).

use crate::ids::{SEED_WRITER, is_id};
use crate::protocol::{
    Invalid, MAX_BATCH, MAX_DATA_BYTES, MAX_DATA_DEPTH, MAX_HOW_BYTES, MAX_SET_REPS,
    MAX_SET_WEIGHT_G, PushRequest, WebWrite,
};
use serde_json::Value;

fn batch_fault(status: u16, code: &'static str, detail: &str) -> Invalid {
    Invalid {
        status,
        code,
        index: None,
        detail: detail.to_string(),
        field: None,
    }
}

fn record_fault(index: usize, code: &'static str, detail: &str) -> Invalid {
    Invalid {
        status: 422,
        code,
        index: Some(index),
        detail: detail.to_string(),
        field: None,
    }
}

fn is_kind(s: &str) -> bool {
    (1..=32).contains(&s.len()) && s.bytes().all(|b| b.is_ascii_lowercase() || b == b'_')
}

/// Checks a pushed batch in order: record count, batch writer, then each record in index order
/// (id, kind, time, writer, seq, seq order, data, data size, data depth); the first fault is returned.
pub(super) fn validate_push(req: &PushRequest) -> Result<(), Invalid> {
    if req.records.len() > MAX_BATCH {
        return Err(batch_fault(413, "batch_too_large", "more than 100 records"));
    }
    if req.records.is_empty() {
        return Err(batch_fault(422, "empty_batch", "no records"));
    }
    if !is_id(&req.writer) || req.writer == SEED_WRITER {
        return Err(batch_fault(422, "bad_writer", "writer is not a usable id"));
    }
    let mut last_seq = 0;
    for (i, r) in req.records.iter().enumerate() {
        if !is_id(&r.id) {
            return Err(record_fault(i, "bad_id", "id is not 32 lowercase hex"));
        }
        if !is_kind(&r.kind) {
            return Err(record_fault(i, "bad_kind", "kind is not [a-z_]{1,32}"));
        }
        if r.changed_at_ms < 0 {
            return Err(record_fault(i, "bad_time", "changed_at_ms is negative"));
        }
        if r.writer != req.writer {
            return Err(record_fault(
                i,
                "writer_mismatch",
                "record writer differs from the batch writer",
            ));
        }
        let seq = match r.seq {
            Some(s) if s > 0 => s,
            _ => {
                return Err(record_fault(i, "bad_seq", "seq is missing or not positive"));
            }
        };
        if seq <= last_seq {
            return Err(record_fault(
                i,
                "seq_order",
                "seq does not strictly increase",
            ));
        }
        last_seq = seq;
        if !r.data.is_object() {
            return Err(record_fault(i, "bad_data", "data is not an object"));
        }
        if r.data.to_string().len() > MAX_DATA_BYTES {
            return Err(record_fault(i, "data_too_large", "data is over 16 KiB"));
        }
        // As on the web: what is stored is logged, and the change log must read it back (serde_json stops at 128).
        if data_depth(&r.data) > MAX_DATA_DEPTH {
            return Err(record_fault(
                i,
                "data_too_deep",
                "data nests more than 16 deep",
            ));
        }
    }
    Ok(())
}

/// How deep a JSON value nests: an object or array is 1 + its deepest child; a scalar is 0.
pub fn data_depth(v: &Value) -> usize {
    match v {
        Value::Object(m) => 1 + m.values().map(data_depth).max().unwrap_or(0),
        Value::Array(a) => 1 + a.iter().map(data_depth).max().unwrap_or(0),
        _ => 0,
    }
}

/// Checks a web batch in order: record count, then each record in index order (id, kind, data, data size,
/// data depth, an exercise's how-to, a new set's numbers, base, an id earlier in the batch); the first
/// fault is returned.
pub(super) fn validate_web(writes: &[WebWrite]) -> Result<(), Invalid> {
    if writes.is_empty() {
        return Err(batch_fault(422, "empty_batch", "no records"));
    }
    if writes.len() > MAX_BATCH {
        return Err(batch_fault(413, "batch_too_large", "more than 100 records"));
    }
    for (i, r) in writes.iter().enumerate() {
        if !is_id(&r.id) {
            return Err(record_fault(i, "bad_id", "id is not 32 lowercase hex"));
        }
        if !is_kind(&r.kind) {
            return Err(record_fault(i, "bad_kind", "kind is not [a-z_]{1,32}"));
        }
        if !r.data.is_object() {
            return Err(record_fault(i, "bad_data", "data is not an object"));
        }
        if r.data.to_string().len() > MAX_DATA_BYTES {
            return Err(record_fault(i, "data_too_large", "data is over 16 KiB"));
        }
        if data_depth(&r.data) > MAX_DATA_DEPTH {
            return Err(record_fault(
                i,
                "data_too_deep",
                "data nests more than 16 deep",
            ));
        }
        if r.kind == "exercise" && !is_how(r.data.get("how")) {
            return Err(record_fault(
                i,
                "bad_how",
                "how is not text of at most 600 bytes",
            ));
        }
        // A stored set's data can't change on the web, and a device may have stored any numbers (R8).
        if r.kind == "set" && r.base_change_no == 0 && !is_set_in_range(&r.data) {
            return Err(record_fault(
                i,
                "bad_set",
                "weight_g or reps is not a whole number in range",
            ));
        }
        if r.base_change_no < 0 {
            return Err(record_fault(i, "bad_base", "base_change_no is negative"));
        }
        if writes[..i].iter().any(|e| e.id == r.id) {
            return Err(record_fault(
                i,
                "duplicate_id",
                "the id is earlier in the batch",
            ));
        }
    }
    Ok(())
}

/// An exercise's `how`: absent, null, or text of at most `MAX_HOW_BYTES`.
fn is_how(how: Option<&Value>) -> bool {
    match how {
        None | Some(Value::Null) => true,
        Some(Value::String(text)) => text.len() <= MAX_HOW_BYTES,
        Some(_) => false,
    }
}

/// A set's `weight_g` and `reps`: whole numbers from 0 to their maximum.
fn is_set_in_range(data: &Value) -> bool {
    let is_up_to = |key: &str, max: u64| {
        data.get(key)
            .and_then(Value::as_u64)
            .is_some_and(|n| n <= max)
    };
    is_up_to("weight_g", MAX_SET_WEIGHT_G) && is_up_to("reps", MAX_SET_REPS)
}

/// A web or MCP write's content refused by the records owner (spec "Content rules of the records owner"): `code` is
/// `bad_text` (a control character) or `bad_value` (a field outside its rule); `field` is the top-level key.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ContentFault {
    pub code: &'static str,
    pub field: String,
    pub detail: String,
}

fn bad_text(field: &str) -> ContentFault {
    ContentFault {
        code: "bad_text",
        field: field.to_string(),
        detail: format!("{field} holds a control character"),
    }
}

fn bad_value(field: &str, rule: &str) -> ContentFault {
    ContentFault {
        code: "bad_value",
        field: field.to_string(),
        detail: format!("{field}: {rule}"),
    }
}

/// The muscle group keys (GLOSSARY "Muscle group"), as the web's `MUSCLE_GROUPS` and the board's codec.
const MUSCLE_GROUPS: [&str; 12] = [
    "chest",
    "back",
    "shoulders",
    "biceps",
    "triceps",
    "forearms",
    "core",
    "quads",
    "hamstrings",
    "glutes",
    "calves",
    "traps",
];
const EQUIPMENT: [&str; 4] = ["dumbbell", "barbell", "bodyweight", "machine"];
/// The web editors' and the board's limits (`exerciseDraft.ts`, `routineDraft.ts`, `routine_draft.h`, `exercise.h`).
const NAME_BYTES: usize = 40;
const SHORT_CHARS: usize = 5;
const NOTE_BYTES: usize = 160;
const TYPE_BYTES: usize = 32;
const MAX_SETS: i64 = 10;
const MAX_REPS: i64 = 100;
pub const MAX_REST_S: i64 = 600;
/// A rest change's `add_ms` (GLOSSARY "Rest change").
pub const MIN_ADD_MS: i64 = 1000;
pub const MAX_ADD_MS: i64 = 600_000;
const MAX_DUMBBELLS: i64 = 10;
const MAX_ITEMS: usize = 50;
pub const MAX_VARIANTS: usize = 9;
const MAX_ROTATION: usize = 20;

/// Checks a web or MCP write's content against its kind's rules (never a board push: spec Q6). A top-level key whose
/// value equals the stored version's is not checked, so a record stored before these rules stays editable; a rule
/// between two keys runs when either changed; an absent key is not checked.
pub fn check_content(kind: &str, data: &Value, stored: Option<&Value>) -> Result<(), ContentFault> {
    let Some(map) = data.as_object() else {
        return Ok(());
    };
    let changed = |key: &str| match map.get(key) {
        None => false,
        Some(v) => stored.and_then(|s| s.get(key)) != Some(v),
    };
    // Every string at any depth under a changed key: no control character, but `\n` in a multi-line text; in an
    // exercise or a routine (the texts people type) no invisible character either. Other kinds carry names from Home
    // Assistant, which are not ours to refuse.
    let invisible = matches!(kind, "exercise" | "routine");
    for (key, value) in map {
        if !changed(key) {
            continue;
        }
        let lines = matches!(
            (kind, key.as_str()),
            ("exercise", "how" | "note") | ("routine", "note")
        );
        if has_control(value, lines, invisible) {
            return Err(bad_text(key));
        }
    }
    match kind {
        "exercise" => check_exercise(map, &changed),
        "routine" => check_routine(map, &changed),
        "rotation" => check_rotation(map, &changed),
        "rest_change" => check_rest_change(map, &changed, stored.is_none()),
        _ => Ok(()),
    }
}

/// Invisible characters that reorder or hide text on the board and the web: zero-width space, the bidi marks,
/// embeddings, overrides and isolates, the line and paragraph separators, and the byte order mark. U+200C and U+200D
/// (zero-width non-joiner and joiner) stay: emoji sequences and some scripts need them. The web drops the same set
/// before it sends (`server/web/src/model/text.ts`).
pub fn is_invisible(c: char) -> bool {
    matches!(c, '\u{200B}' | '\u{200E}' | '\u{200F}' | '\u{202A}'..='\u{202E}' | '\u{2066}'..='\u{2069}'
        | '\u{2028}' | '\u{2029}' | '\u{FEFF}')
}

/// A control character in any string of `v` (keys of objects too), or an invisible one when `invisible`; `\n` is
/// allowed when `lines`.
fn has_control(v: &Value, lines: bool, invisible: bool) -> bool {
    let text = |s: &str| {
        s.chars()
            .any(|c| (c.is_control() && !(lines && c == '\n')) || (invisible && is_invisible(c)))
    };
    match v {
        Value::String(s) => text(s),
        Value::Array(a) => a.iter().any(|x| has_control(x, lines, invisible)),
        Value::Object(m) => m
            .iter()
            .any(|(k, x)| text(k) || has_control(x, lines, invisible)),
        _ => false,
    }
}

type Map = serde_json::Map<String, Value>;

/// A name: 1-40 bytes with no white space at either end (the web trims a name before it sends it).
fn is_name(v: &Value) -> bool {
    v.as_str()
        .is_some_and(|s| !s.is_empty() && s.trim() == s && s.len() <= NAME_BYTES)
}

fn is_text(v: &Value, min: usize, max_bytes: usize) -> bool {
    v.as_str()
        .is_some_and(|s| (min..=max_bytes).contains(&s.len()))
}

fn is_int(v: &Value, min: i64, max: i64) -> bool {
    v.as_i64().is_some_and(|n| (min..=max).contains(&n))
}

fn is_hex32(v: &Value) -> bool {
    v.as_str().is_some_and(is_id)
}

fn is_group(v: &Value) -> bool {
    v.as_str().is_some_and(|s| MUSCLE_GROUPS.contains(&s))
}

fn check_exercise(m: &Map, changed: &dyn Fn(&str) -> bool) -> Result<(), ContentFault> {
    let rule = |key: &str, ok: &dyn Fn(&Value) -> bool, what: &str| match m.get(key) {
        Some(v) if changed(key) && !ok(v) => Err(bad_value(key, what)),
        _ => Ok(()),
    };
    rule(
        "name",
        &is_name,
        "text of 1-40 bytes, no space at either end",
    )?;
    rule(
        "short",
        &|v| v.is_null() || v.as_str().is_some_and(|s| s.chars().count() <= SHORT_CHARS),
        "null or at most 5 characters",
    )?;
    rule(
        "note",
        &|v| is_text(v, 0, NOTE_BYTES),
        "text of at most 160 bytes",
    )?;
    rule(
        "primary",
        &|v| v.is_null() || is_group(v),
        "null or a muscle group",
    )?;
    rule(
        "secondary",
        &|v| {
            v.as_array().is_some_and(|a| {
                a.iter().all(is_group) && a.iter().enumerate().all(|(i, g)| !a[..i].contains(g))
            })
        },
        "distinct muscle groups",
    )?;
    rule(
        "equipment",
        &|v| v.as_str().is_some_and(|s| EQUIPMENT.contains(&s)),
        "dumbbell, barbell, bodyweight or machine",
    )?;
    rule(
        "dumbbells",
        &|v| v.is_null() || is_int(v, 1, MAX_DUMBBELLS),
        "null or 1-10",
    )?;
    rule(
        "weight_g",
        &|v| is_int(v, 0, MAX_SET_WEIGHT_G as i64),
        "0-500000",
    )?;
    rule("sets", &|v| is_int(v, 1, MAX_SETS), "1-10")?;
    rule("reps", &|v| is_int(v, 1, MAX_REPS), "1-100")?;
    rule("rest_s", &|v| is_int(v, 0, MAX_REST_S), "0-600")?;
    rule(
        "picture_upload",
        &|v| v.is_null() || is_hex32(v),
        "null or 32 hex",
    )?;
    rule(
        "handle_id",
        &|v| v.is_null() || is_hex32(v),
        "null or 32 hex",
    )?;
    // Between two keys: runs when either changed; the fault names the one that changed (primary first).
    if changed("primary") || changed("secondary") {
        let primary = m.get("primary").filter(|p| !p.is_null());
        let secondary = m.get("secondary").and_then(Value::as_array);
        if let (Some(p), Some(s)) = (primary, secondary)
            && s.contains(p)
        {
            let field = if changed("primary") {
                "primary"
            } else {
                "secondary"
            };
            return Err(bad_value(field, "primary is also in secondary"));
        }
    }
    Ok(())
}

/// An item of a routine's list: an exercise (`exercise_id` 32 hex, `sets`, `reps`, `rest_s` in range when present,
/// other keys kept) or, where `block` is allowed, the variant block.
fn is_item(v: &Value, block: bool) -> bool {
    let Some(m) = v.as_object() else { return false };
    if m.get("variant_block")
        .is_some_and(|b| b == &Value::Bool(true))
    {
        return block;
    }
    let in_range = |key: &str, min: i64, max: i64| m.get(key).is_none_or(|v| is_int(v, min, max));
    m.get("exercise_id").is_some_and(is_hex32)
        && in_range("sets", 1, MAX_SETS)
        && in_range("reps", 1, MAX_REPS)
        && in_range("rest_s", 0, MAX_REST_S)
}

fn is_block(v: &Value) -> bool {
    v.get("variant_block") == Some(&Value::Bool(true))
}

fn check_routine(m: &Map, changed: &dyn Fn(&str) -> bool) -> Result<(), ContentFault> {
    let rule = |key: &str, ok: &dyn Fn(&Value) -> bool, what: &str| match m.get(key) {
        Some(v) if changed(key) && !ok(v) => Err(bad_value(key, what)),
        _ => Ok(()),
    };
    rule(
        "name",
        &is_name,
        "text of 1-40 bytes, no space at either end",
    )?;
    rule(
        "short",
        &|v| v.is_null() || v.as_str().is_some_and(|s| s.chars().count() <= SHORT_CHARS),
        "null or at most 5 characters",
    )?;
    rule("type", &|v| is_text(v, 1, TYPE_BYTES), "text of 1-32 bytes")?;
    rule(
        "note",
        &|v| is_text(v, 0, NOTE_BYTES),
        "text of at most 160 bytes",
    )?;
    rule(
        "items",
        &|v| {
            v.as_array().is_some_and(|a| {
                a.len() <= MAX_ITEMS
                    && a.iter().all(|i| is_item(i, true))
                    && a.iter().filter(|i| is_block(i)).count() <= 1
            })
        },
        "at most 50 exercises and one variant block",
    )?;
    rule(
        "variants",
        &|v| {
            v.as_array().is_some_and(|a| {
                a.len() <= MAX_VARIANTS
                    && a.iter().all(|list| {
                        list.as_array().is_some_and(|l| {
                            l.len() <= MAX_ITEMS && l.iter().all(|i| is_item(i, false))
                        })
                    })
            })
        },
        "at most 9 lists of at most 50 exercises",
    )?;
    // Between two keys: variants need the block in items.
    if changed("items") || changed("variants") {
        let has_variants = m
            .get("variants")
            .and_then(Value::as_array)
            .is_some_and(|a| {
                a.iter()
                    .any(|l| l.as_array().is_some_and(|l| !l.is_empty()))
            });
        let has_block = m
            .get("items")
            .and_then(Value::as_array)
            .is_some_and(|a| a.iter().any(is_block));
        if has_variants && !has_block {
            let field = if changed("items") {
                "items"
            } else {
                "variants"
            };
            return Err(bad_value(field, "variants need the variant block in items"));
        }
    }
    Ok(())
}

fn check_rotation(m: &Map, changed: &dyn Fn(&str) -> bool) -> Result<(), ContentFault> {
    match m.get("routine_ids") {
        Some(v) if changed("routine_ids") => {
            let ok = v.as_array().is_some_and(|a| {
                a.len() <= MAX_ROTATION
                    && a.iter().all(is_hex32)
                    && a.iter().enumerate().all(|(i, id)| !a[..i].contains(id))
            });
            if ok {
                Ok(())
            } else {
                Err(bad_value("routine_ids", "at most 20 distinct routine ids"))
            }
        }
        _ => Ok(()),
    }
}

/// A `rest_change` (GLOSSARY "Rest change"): a key is checked when it changed; an absent one is refused only on a new
/// record (a stored one, perhaps pushed by the board with any numbers, stays hideable).
fn check_rest_change(
    m: &Map,
    changed: &dyn Fn(&str) -> bool,
    is_new: bool,
) -> Result<(), ContentFault> {
    type Rule<'a> = (&'a str, &'a dyn Fn(&Value) -> bool, &'a str);
    let rules: [Rule; 3] = [
        ("session_id", &is_hex32, "a session id, 32 lowercase hex"),
        ("set_id", &is_hex32, "a set id, 32 lowercase hex"),
        (
            "add_ms",
            &|v| is_int(v, 1000, 600_000),
            "a whole number of ms, 1000 to 600000",
        ),
    ];
    for (key, ok, rule) in rules {
        match m.get(key) {
            Some(v) if changed(key) && !ok(v) => return Err(bad_value(key, rule)),
            None if is_new => return Err(bad_value(key, rule)),
            _ => {}
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn exercise() -> Value {
        json!({"name": "Bench press", "short": null, "primary": "chest", "secondary": ["triceps"],
               "equipment": "barbell", "weight_g": 0, "sets": 3, "reps": 10, "rest_s": 90, "note": "",
               "how": "1. Lie down.\n2. Press.", "picture": null, "handle_id": null})
    }

    fn routine() -> Value {
        json!({"name": "Routine A", "short": "A", "type": "full_body", "note": "",
               "items": [{"exercise_id": "a".repeat(32), "sets": 3, "reps": 10, "rest_s": 90},
                         {"variant_block": true}],
               "variants": [[{"exercise_id": "b".repeat(32), "sets": 3, "reps": 10, "rest_s": 90}]]})
    }

    fn with(mut v: Value, key: &str, value: Value) -> Value {
        v[key] = value;
        v
    }

    fn fault(kind: &str, data: &Value, stored: Option<&Value>) -> (&'static str, String) {
        let f = check_content(kind, data, stored).expect_err("refused");
        (f.code, f.field)
    }

    fn value(field: &str) -> (&'static str, String) {
        ("bad_value", field.to_string())
    }

    fn rest_change() -> Value {
        json!({"session_id": "5".repeat(32), "set_id": "e".repeat(32), "add_ms": 60000})
    }

    #[test]
    fn rest_change_limits() {
        assert!(check_content("rest_change", &rest_change(), None).is_ok());
        for bad in [json!(999), json!(600001), json!(1.5), json!("60000")] {
            let data = with(rest_change(), "add_ms", bad);
            assert_eq!(fault("rest_change", &data, None), value("add_ms"));
        }
        for key in ["set_id", "session_id"] {
            for bad in [json!("E".repeat(32)), json!("e".repeat(31)), json!(7)] {
                let data = with(rest_change(), key, bad);
                assert_eq!(fault("rest_change", &data, None), value(key));
            }
            let mut absent = rest_change();
            absent.as_object_mut().unwrap().remove(key);
            assert_eq!(fault("rest_change", &absent, None), value(key));
        }
        let mut absent = rest_change();
        absent.as_object_mut().unwrap().remove("add_ms");
        assert_eq!(fault("rest_change", &absent, None), value("add_ms"));
    }

    #[test]
    fn a_stored_rest_change_checks_only_changed_keys() {
        let pushed = with(rest_change(), "add_ms", json!(5));
        assert!(check_content("rest_change", &pushed, Some(&pushed)).is_ok());
        let mut no_session = rest_change();
        no_session.as_object_mut().unwrap().remove("session_id");
        assert!(check_content("rest_change", &no_session, Some(&no_session)).is_ok());
    }

    #[test]
    fn every_seed_record_passes() {
        let seed = crate::slices::records::seams::seed_records();
        assert_eq!(seed.len(), 23);
        for r in &seed {
            assert_eq!(
                check_content(&r.kind, &r.data, None),
                Ok(()),
                "{} {}",
                r.kind,
                r.id
            );
        }
    }

    #[test]
    fn a_control_character_anywhere_is_bad_text() {
        let e = with(exercise(), "name", json!("Bench\u{0000}"));
        assert_eq!(fault("exercise", &e, None), ("bad_text", "name".into()));
        let mut r = routine();
        r["items"][0]["x_extra"] = json!("esc\u{001b}");
        assert_eq!(fault("routine", &r, None), ("bad_text", "items".into()));
        let t = json!({"label": "Gym\tlight", "entity_id": "light.gym"});
        assert_eq!(fault("trigger", &t, None), ("bad_text", "label".into()));
        // Any other kind passes without it.
        assert_eq!(
            check_content("trigger", &json!({"label": "Gym light"}), None),
            Ok(())
        );
    }

    #[test]
    fn invisible_characters_are_bad_text_in_exercises_and_routines() {
        for c in [
            '\u{200B}', '\u{200E}', '\u{200F}', '\u{202A}', '\u{202E}', '\u{2066}', '\u{2069}',
            '\u{2028}', '\u{2029}', '\u{FEFF}',
        ] {
            let e = with(exercise(), "note", json!(format!("seat{c}4")));
            assert_eq!(
                fault("exercise", &e, None),
                ("bad_text", "note".into()),
                "{c:?}"
            );
            let r = with(routine(), "name", json!(format!("Routine{c}A")));
            assert_eq!(
                fault("routine", &r, None),
                ("bad_text", "name".into()),
                "{c:?}"
            );
        }
        // The joiners stay: an emoji sequence and some scripts need them.
        let e = with(
            exercise(),
            "note",
            json!("with \u{1F468}\u{200D}\u{1F467} and \u{200C}"),
        );
        assert_eq!(check_content("exercise", &e, None), Ok(()));
        // Other kinds carry Home Assistant's names: not refused there.
        let t = json!({"label": "Gym\u{200B}light", "entity_id": "light.gym"});
        assert_eq!(check_content("trigger", &t, None), Ok(()));
    }

    #[test]
    fn a_name_has_no_space_at_either_end() {
        for bad in ["", " ", "   ", " Bench", "Bench ", "\u{00A0}Bench"] {
            let e = with(exercise(), "name", json!(bad));
            assert_eq!(fault("exercise", &e, None), value("name"), "{bad:?}");
            let r = with(routine(), "name", json!(bad));
            assert_eq!(fault("routine", &r, None), value("name"), "{bad:?}");
        }
        let e = with(exercise(), "name", json!("Bench press 2"));
        assert_eq!(check_content("exercise", &e, None), Ok(()));
    }

    #[test]
    fn newlines_only_in_how_and_note() {
        let e = with(
            with(exercise(), "how", json!("1. a\n2. b")),
            "note",
            json!("seat at 4\nback 2"),
        );
        assert_eq!(check_content("exercise", &e, None), Ok(()));
        let r = with(routine(), "note", json!("easy week\nlight"));
        assert_eq!(check_content("routine", &r, None), Ok(()));
        let e = with(exercise(), "name", json!("Bench\npress"));
        assert_eq!(fault("exercise", &e, None), ("bad_text", "name".into()));
        let r = with(routine(), "name", json!("A\nB"));
        assert_eq!(fault("routine", &r, None), ("bad_text", "name".into()));
        // A carriage return is not a newline.
        let e = with(exercise(), "note", json!("a\r\nb"));
        assert_eq!(fault("exercise", &e, None), ("bad_text", "note".into()));
    }

    #[test]
    fn an_unchanged_key_is_not_checked() {
        let old = with(exercise(), "name", json!("N".repeat(60)));
        let new = with(old.clone(), "note", json!("seat at 4"));
        assert_eq!(check_content("exercise", &new, Some(&old)), Ok(()));
        let renamed = with(old.clone(), "name", json!("M".repeat(60)));
        assert_eq!(fault("exercise", &renamed, Some(&old)), value("name"));
        // A control character stored by the board stays too.
        let old = with(exercise(), "note", json!("tab\there"));
        let new = with(old.clone(), "sets", json!(4));
        assert_eq!(check_content("exercise", &new, Some(&old)), Ok(()));
    }

    #[test]
    fn a_two_key_rule_runs_when_either_key_changed() {
        let stored = exercise();
        let e = with(stored.clone(), "primary", json!("triceps"));
        assert_eq!(fault("exercise", &e, Some(&stored)), value("primary"));
        let e = with(stored.clone(), "secondary", json!(["chest"]));
        assert_eq!(fault("exercise", &e, Some(&stored)), value("secondary"));
        let stored = routine();
        let r = with(
            stored.clone(),
            "items",
            json!([{"exercise_id": "a".repeat(32)}]),
        );
        assert_eq!(fault("routine", &r, Some(&stored)), value("items"));
        let no_block = with(with(routine(), "items", json!([])), "variants", json!([]));
        let r = with(
            no_block.clone(),
            "variants",
            json!([[{"exercise_id": "b".repeat(32)}]]),
        );
        assert_eq!(fault("routine", &r, Some(&no_block)), value("variants"));
        // Empty variant lists need no block; a block without variants is fine.
        let r = with(no_block.clone(), "variants", json!([[]]));
        assert_eq!(check_content("routine", &r, None), Ok(()));
        let r = with(routine(), "variants", json!([]));
        assert_eq!(check_content("routine", &r, None), Ok(()));
    }

    #[test]
    fn an_absent_key_is_not_checked() {
        let mut e = exercise();
        for key in ["sets", "name", "primary", "equipment"] {
            e.as_object_mut().unwrap().remove(key);
        }
        assert_eq!(check_content("exercise", &e, None), Ok(()));
        assert_eq!(
            check_content("routine", &json!({"name": "R"}), None),
            Ok(())
        );
        assert_eq!(check_content("rotation", &json!({}), None), Ok(()));
    }

    #[test]
    fn exercise_limits() {
        let base = exercise();
        assert_eq!(check_content("exercise", &base, None), Ok(()));
        for (key, v) in [
            ("name", json!("x".repeat(41))),
            ("name", json!("")),
            ("name", json!(5)),
            ("short", json!("ABCDEF")),
            ("note", json!("n".repeat(161))),
            ("primary", json!("wings")),
            ("secondary", json!(["triceps", "triceps"])),
            ("secondary", json!(["wings"])),
            ("equipment", json!("kettlebell")),
            ("sets", json!(11)),
            ("sets", json!(0)),
            ("reps", json!(0)),
            ("reps", json!(101)),
            ("rest_s", json!(601)),
            ("rest_s", json!(-1)),
            ("dumbbells", json!(0)),
            ("dumbbells", json!(11)),
            ("weight_g", json!(500_001)),
            ("weight_g", json!(2.5)),
            ("handle_id", json!("not hex")),
            ("picture_upload", json!("A".repeat(32))),
        ] {
            let e = with(base.clone(), key, v.clone());
            assert_eq!(fault("exercise", &e, None), value(key), "{key} = {v}");
        }
        // Primary in secondary on a new record: both keys changed, the fault names primary.
        let e = with(base.clone(), "secondary", json!(["chest"]));
        assert_eq!(fault("exercise", &e, None), value("primary"));
        for (key, v) in [
            ("name", json!("x".repeat(40))),
            ("short", json!("ÄBCDE")),
            ("short", json!(null)),
            ("note", json!("n".repeat(160))),
            ("primary", json!(null)),
            ("dumbbells", json!(null)),
            ("dumbbells", json!(10)),
            ("weight_g", json!(500_000)),
            ("handle_id", json!("c".repeat(32))),
        ] {
            let e = with(base.clone(), key, v.clone());
            assert_eq!(check_content("exercise", &e, None), Ok(()), "{key} = {v}");
        }
    }

    #[test]
    fn routine_limits() {
        let item = json!({"exercise_id": "a".repeat(32), "sets": 3, "reps": 10, "rest_s": 90});
        let block = json!({"variant_block": true});
        let cases = [
            ("items", json!([block.clone(), block.clone()])),
            ("items", json!(vec![item.clone(); 51])),
            ("items", json!([{"exercise_id": "a".repeat(32), "sets": 0}])),
            ("items", json!([{"exercise_id": "a".repeat(31)}])),
            ("items", json!(["x"])),
            ("variants", json!(vec![json!([item.clone()]); 10])),
            ("variants", json!([[block.clone()]])),
            ("variants", json!([vec![item.clone(); 51]])),
            ("type", json!("")),
            ("type", json!("t".repeat(33))),
            ("name", json!("r".repeat(41))),
        ];
        for (key, v) in cases {
            let r = with(routine(), key, v.clone());
            assert_eq!(fault("routine", &r, None), value(key), "{key} = {v}");
        }
        let r = with(
            routine(),
            "items",
            json!([item.clone(), {"variant_block": true, "x": 1}]),
        );
        assert_eq!(check_content("routine", &r, None), Ok(()));
        let r = with(routine(), "type", json!("arms day"));
        assert_eq!(check_content("routine", &r, None), Ok(()));
    }

    #[test]
    fn rotation_limits() {
        let ids: Vec<String> = (0..21).map(|n| format!("{n:032x}")).collect();
        let r = json!({ "routine_ids": ids });
        assert_eq!(fault("rotation", &r, None), value("routine_ids"));
        let r = json!({ "routine_ids": [ids[0], ids[0]] });
        assert_eq!(fault("rotation", &r, None), value("routine_ids"));
        let r = json!({ "routine_ids": ["nope"] });
        assert_eq!(fault("rotation", &r, None), value("routine_ids"));
        let r = json!({ "routine_ids": ids[..20] });
        assert_eq!(check_content("rotation", &r, None), Ok(()));
    }
}
