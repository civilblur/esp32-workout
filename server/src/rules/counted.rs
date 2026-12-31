//! GLOSSARY "Counted" (R22), the one copy on the server, for `stats` and `live_session`: which sets and sessions the
//! stats, days and rules see. Lenient (R8): what the device would not read counts nothing.

use crate::day::Day;
use serde_json::Value;

/// The muscle group keys (GLOSSARY "Muscle group").
pub const GROUPS: [&str; 12] = [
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

pub const EQUIPMENT: [&str; 4] = ["dumbbell", "barbell", "bodyweight", "machine"];

/// Whether the device reads an exercise from the data (`decode_exercise`); what it refuses counts no sets.
pub fn is_readable_exercise(data: &Value) -> bool {
    let is_group = |v: &Value| v.as_str().is_some_and(|g| GROUPS.contains(&g));
    data.get("name").is_some_and(Value::is_string)
        && data.get("primary").is_some_and(is_group)
        // Absent is none; anything else must be a list of groups.
        && data
            .get("secondary")
            .is_none_or(|v| v.as_array().is_some_and(|a| a.iter().all(is_group)))
        && data
            .get("equipment")
            .and_then(Value::as_str)
            .is_some_and(|e| EQUIPMENT.contains(&e))
}

/// What a set that can count holds; `None` for one that never counts (hidden is the caller's to check).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SetFields {
    pub session_id: String,
    pub exercise_id: String,
    pub weight_g: i64,
    pub reps: i64,
    /// `logged_at_ms`, else the record's change time.
    pub logged_at_ms: i64,
}

pub fn set_fields(data: &Value, changed_at_ms: i64) -> Option<SetFields> {
    let text = |k: &str| data.get(k).and_then(Value::as_str).map(str::to_string);
    let int = |k: &str| data.get(k).and_then(Value::as_i64);
    Some(SetFields {
        session_id: text("session_id")?,
        exercise_id: text("exercise_id")?,
        weight_g: int("weight_g")?,
        reps: int("reps")?,
        logged_at_ms: int("logged_at_ms").unwrap_or(changed_at_ms),
    })
}

/// A session's day; a session without one counts no sets.
pub fn session_day(data: &Value) -> Option<Day> {
    data.get("day").and_then(Value::as_str).and_then(Day::parse)
}

/// A session is seen when not hidden, or when one of its sets that can count changed after the hide (spec
/// "Deletes"). `newest_set_changed_at_ms`: the newest change time of its unhidden sets whose exercise is readable.
pub fn is_session_shown(
    hidden: bool,
    changed_at_ms: i64,
    newest_set_changed_at_ms: Option<i64>,
) -> bool {
    !hidden || newest_set_changed_at_ms.is_some_and(|n| n > changed_at_ms)
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn a_readable_exercise_needs_name_primary_and_equipment() {
        let ok = json!({"name": "Bench", "primary": "chest", "equipment": "barbell"});
        assert!(is_readable_exercise(&ok));
        assert!(!is_readable_exercise(
            &json!({"name": "Bench", "primary": "wings", "equipment": "barbell"})
        ));
        assert!(!is_readable_exercise(
            &json!({"name": "Bench", "primary": "chest", "equipment": "barbell", "secondary": ["wings"]})
        ));
    }

    #[test]
    fn a_hidden_session_is_seen_again_after_a_later_set() {
        assert!(is_session_shown(false, 10, None));
        assert!(!is_session_shown(true, 10, Some(10)));
        assert!(is_session_shown(true, 10, Some(11)));
    }

    #[test]
    fn set_fields_fall_back_to_the_change_time() {
        let f = set_fields(
            &json!({"session_id": "s", "exercise_id": "e", "weight_g": 1, "reps": 2}),
            7,
        )
        .unwrap();
        assert_eq!(f.logged_at_ms, 7);
        assert!(
            set_fields(
                &json!({"session_id": "s", "exercise_id": "e", "reps": 2}),
                7
            )
            .is_none()
        );
    }
}
