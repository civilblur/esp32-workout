//! The training slice's pure rules: records read leniently (as the web's `parseRecord`), what counts (GLOSSARY
//! "Counted", the web's `counted.ts`), the running session (the web's `runningSession`), and the retry-safe ids.

use crate::day::Day;
use crate::ids::{is_id, sha256_hex};
use crate::protocol::PulledRecord;
use crate::rules::counted::is_readable_exercise;
use serde::Deserialize;
use serde_json::Value;
use std::collections::HashSet;

/// How far a new session's `day` may be from the server's UTC date, in days (Owner question Q5: no logging for a past
/// day; one day either way for the assistant's time zone).
pub const DAY_SLACK: i32 = 1;
/// How long after a record was made the same `request_id` with the same content is a retry (spec "Retry-safe
/// creates").
pub const RETRY_WINDOW_MS: i64 = 900_000;
/// The settings' session gap when none is stored (GLOSSARY "Running session").
pub const DEFAULT_SESSION_GAP_MIN: i64 = 120;

/// The first 32 hex of `sha256(tool_what + "\n" + scope + "\n" + request_id)`: the id a create makes, the same on a
/// retry by the same credential.
pub fn created_id(tool_what: &str, scope: &str, request_id: &str) -> String {
    sha256_hex(format!("{tool_what}\n{scope}\n{request_id}"))[..32].to_string()
}

/// 1–64 characters of `[A-Za-z0-9_-]`.
pub fn is_request_id(s: &str) -> bool {
    (1..=64).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}

/// For a field where `null` means "clear": absent is `None`, `null` is `Some(None)`, a value `Some(Some(v))`
/// (`#[serde(default, deserialize_with = "…nullable")]`).
pub fn nullable<'de, D, T>(d: D) -> Result<Option<Option<T>>, D::Error>
where
    D: serde::Deserializer<'de>,
    T: serde::Deserialize<'de>,
{
    Ok(Some(Option::deserialize(d)?))
}

/// A whole number of a data key.
pub fn int(data: &Value, key: &str) -> Option<i64> {
    data.get(key).and_then(Value::as_i64)
}

pub fn text<'a>(data: &'a Value, key: &str) -> Option<&'a str> {
    data.get(key).and_then(Value::as_str)
}

/// A logged set as the web reads it; none when a key the set needs is missing.
#[derive(Debug, Clone)]
pub struct SetRec {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub changed_at_ms: i64,
    pub session_id: String,
    pub exercise_id: String,
    pub set_no: i64,
    pub weight_g: i64,
    pub reps: i64,
    pub logged_at_ms: i64,
    pub corrects: Option<String>,
}

pub fn parse_set(p: &PulledRecord) -> Option<SetRec> {
    let d = &p.record.data;
    Some(SetRec {
        id: p.record.id.clone(),
        change_no: p.change_no,
        hidden: p.record.hidden,
        changed_at_ms: p.record.changed_at_ms,
        session_id: text(d, "session_id")?.to_string(),
        exercise_id: text(d, "exercise_id")?.to_string(),
        set_no: int(d, "set_no").unwrap_or(1),
        weight_g: int(d, "weight_g")?,
        reps: int(d, "reps")?,
        logged_at_ms: int(d, "logged_at_ms").unwrap_or(p.record.changed_at_ms),
        corrects: text(d, "corrects").map(str::to_string),
    })
}

#[derive(Debug, Clone)]
pub struct SessionRec {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub changed_at_ms: i64,
    pub routine_id: Option<String>,
    pub variant: Option<i64>,
    pub started_at_ms: Option<i64>,
    pub day: Option<String>,
}

pub fn parse_session(p: &PulledRecord) -> SessionRec {
    let d = &p.record.data;
    SessionRec {
        id: p.record.id.clone(),
        change_no: p.change_no,
        hidden: p.record.hidden,
        changed_at_ms: p.record.changed_at_ms,
        routine_id: text(d, "routine_id").map(str::to_string),
        variant: int(d, "variant").filter(|v| *v > 0),
        started_at_ms: int(d, "started_at_ms"),
        day: text(d, "day")
            .filter(|s| Day::parse(s).is_some())
            .map(str::to_string),
    }
}

/// The settings' session gap in minutes, read as the web reads it.
pub fn session_gap_min(settings: Option<&Value>) -> i64 {
    settings
        .and_then(|d| int(d, "session_gap_min"))
        .unwrap_or(DEFAULT_SESSION_GAP_MIN)
}

/// What counts (GLOSSARY "Counted"): the readable exercises (hidden ones too) and the counted sessions.
pub struct Counted {
    pub exercises: HashSet<String>,
    pub sessions: HashSet<String>,
}

impl Counted {
    pub fn new(exercises: &[PulledRecord], sessions: &[SessionRec], sets: &[SetRec]) -> Counted {
        let exercises: HashSet<String> = exercises
            .iter()
            .filter(|e| is_readable_exercise(&e.record.data))
            .map(|e| e.record.id.clone())
            .collect();
        // A session without a day is none: neither the device nor the server can place it.
        let dated: Vec<&SessionRec> = sessions.iter().filter(|s| s.day.is_some()).collect();
        let mut counted: HashSet<String> = dated
            .iter()
            .filter(|s| !s.hidden)
            .map(|s| s.id.clone())
            .collect();
        // R22: a set of a deleted session that changed after the delete brings the session back.
        for set in sets {
            if let Some(s) = dated.iter().find(|s| s.id == set.session_id)
                && s.hidden
                && !set.hidden
                && set.changed_at_ms > s.changed_at_ms
                && exercises.contains(&set.exercise_id)
            {
                counted.insert(s.id.clone());
            }
        }
        Counted {
            exercises,
            sessions: counted,
        }
    }

    pub fn is_set_counted(&self, set: &SetRec) -> bool {
        !set.hidden
            && self.exercises.contains(&set.exercise_id)
            && self.sessions.contains(&set.session_id)
    }
}

/// The running session (GLOSSARY "Running session").
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Running {
    pub session_id: String,
    pub routine_id: Option<String>,
    pub variant: Option<i64>,
    pub day: Option<String>,
}

/// The session of the newest counted set while that set is younger than the session gap (the web's
/// `runningSession`, the device's `find_running_session`).
pub fn running_session(
    sessions: &[SessionRec],
    sets: &[SetRec],
    counted: &Counted,
    gap_min: i64,
    now_ms: i64,
) -> Option<Running> {
    let mut newest: Option<&SetRec> = None;
    for set in sets {
        if counted.is_set_counted(set) && newest.is_none_or(|n| set.logged_at_ms >= n.logged_at_ms)
        {
            newest = Some(set);
        }
    }
    let newest = newest?;
    if now_ms - newest.logged_at_ms >= gap_min * 60_000 {
        return None;
    }
    let s = sessions.iter().find(|s| s.id == newest.session_id)?;
    Some(Running {
        session_id: s.id.clone(),
        routine_id: s.routine_id.clone(),
        variant: s.variant,
        day: s.day.clone(),
    })
}

/// The running session a new set joins: the running one when its routine is the given one (none matching none), as
/// the web's `planLogSet`; else a new session starts.
pub fn joined<'a>(running: Option<&'a Running>, routine_id: Option<&str>) -> Option<&'a Running> {
    running.filter(|r| r.routine_id.as_deref() == routine_id)
}

/// The next `set_no` of an exercise in a session: its shown sets there, plus one (the web's `countSetsDone`).
pub fn next_set_no(sets: &[SetRec], session_id: &str, exercise_id: &str) -> i64 {
    1 + sets
        .iter()
        .filter(|s| !s.hidden && s.session_id == session_id && s.exercise_id == exercise_id)
        .count() as i64
}

/// A new session's day: `YYYY-MM-DD` within `DAY_SLACK` days of the server's UTC date.
pub fn day_near(day: &str, now_ms: i64) -> bool {
    let today = Day::from_ms_utc(now_ms);
    Day::parse(day).is_some_and(|d| (d.0 - today.0).abs() <= DAY_SLACK)
}

/// `2026-12-24 10:00:00 UTC` for a time in ms.
pub fn utc_time(ms: i64) -> String {
    let day = Day::from_ms_utc(ms);
    let secs = ms.div_euclid(1000).rem_euclid(86_400);
    format!(
        "{day} {:02}:{:02}:{:02} UTC",
        secs / 3600,
        secs / 60 % 60,
        secs % 60
    )
}

/// An id is 32 lower-case hex.
pub fn is_record_id(s: &str) -> bool {
    is_id(s)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::protocol::Record;
    use serde_json::json;

    const T0: i64 = 1_798_106_400_000;
    const MIN: i64 = 60_000;

    fn pulled(kind: &str, id: &str, hidden: bool, changed: i64, data: Value) -> PulledRecord {
        PulledRecord {
            record: Record {
                id: id.into(),
                kind: kind.into(),
                changed_at_ms: changed,
                approx: false,
                writer: "a".repeat(32),
                seq: None,
                hidden,
                data,
            },
            change_no: 1,
        }
    }

    fn bench() -> PulledRecord {
        pulled(
            "exercise",
            "e1",
            false,
            0,
            json!({"name": "Bench", "primary": "chest", "equipment": "barbell"}),
        )
    }

    fn session(id: &str, routine: Option<&str>, hidden: bool) -> SessionRec {
        parse_session(&pulled(
            "session",
            id,
            hidden,
            T0,
            json!({"routine_id": routine, "variant": null, "started_at_ms": T0, "day": "2026-12-24"}),
        ))
    }

    fn set(id: &str, session: &str, exercise: &str, at: i64, hidden: bool) -> SetRec {
        parse_set(&pulled(
            "set",
            id,
            hidden,
            at,
            json!({"session_id": session, "exercise_id": exercise, "set_no": 1, "weight_g": 1000,
                   "reps": 5, "logged_at_ms": at}),
        ))
        .unwrap()
    }

    fn running(sessions: &[SessionRec], sets: &[SetRec], now: i64) -> Option<Running> {
        let counted = Counted::new(&[bench()], sessions, sets);
        running_session(sessions, sets, &counted, 120, now)
    }

    #[test]
    fn no_counted_set_runs_nothing() {
        assert_eq!(running(&[session("s1", None, false)], &[], T0), None);
    }

    #[test]
    fn the_newest_counted_set_runs_its_session_until_the_gap() {
        let sessions = [session("s1", Some("r1"), false)];
        let sets = [set("a", "s1", "e1", T0, false)];
        let r = running(&sessions, &sets, T0 + 119 * MIN).unwrap();
        assert_eq!(r.session_id, "s1");
        assert_eq!(r.routine_id.as_deref(), Some("r1"));
        assert_eq!(running(&sessions, &sets, T0 + 120 * MIN), None);
    }

    #[test]
    fn a_hidden_or_uncounted_newest_set_keeps_nothing_running() {
        let sessions = [session("s1", None, false), session("s2", None, true)];
        // The newest set is hidden; the one before is too old.
        let sets = [
            set("a", "s1", "e1", T0 - 200 * MIN, false),
            set("b", "s1", "e1", T0, true),
        ];
        assert_eq!(running(&sessions, &sets, T0 + MIN), None);
        // Of an unreadable exercise, or of a hidden session: not counted.
        let sets = [set("c", "s1", "nope", T0, false)];
        assert_eq!(running(&sessions, &sets, T0 + MIN), None);
        let sets = [set("d", "s2", "e1", T0 - 1, false)];
        assert_eq!(running(&sessions, &sets, T0 + MIN), None);
    }

    #[test]
    fn another_routine_starts_a_new_session_and_none_joins_none() {
        let with_routine = Running {
            session_id: "s1".into(),
            routine_id: Some("r1".into()),
            variant: None,
            day: None,
        };
        assert!(joined(Some(&with_routine), Some("r1")).is_some());
        assert!(joined(Some(&with_routine), Some("r2")).is_none());
        assert!(joined(Some(&with_routine), None).is_none());
        let free = Running {
            routine_id: None,
            ..with_routine
        };
        assert!(joined(Some(&free), None).is_some());
        assert!(joined(Some(&free), Some("r1")).is_none());
        assert!(joined(None, None).is_none());
    }

    #[test]
    fn set_no_counts_the_exercises_shown_sets() {
        let sets = [
            set("a", "s1", "e1", T0, false),
            set("b", "s1", "e1", T0 + 1, true),
            set("c", "s1", "e2", T0 + 2, false),
            set("d", "s2", "e1", T0 + 3, false),
        ];
        assert_eq!(next_set_no(&sets, "s1", "e1"), 2);
        assert_eq!(next_set_no(&sets, "s1", "e3"), 1);
    }

    #[test]
    fn created_id_is_stable_and_differs_per_scope_and_tool() {
        let a = created_id("log_set/set", "mcp:1", "bench-1");
        assert_eq!(a.len(), 32);
        assert!(is_id(&a));
        assert_eq!(a, created_id("log_set/set", "mcp:1", "bench-1"));
        assert_ne!(a, created_id("log_set/set", "mcp:2", "bench-1"));
        assert_ne!(a, created_id("log_set/session", "mcp:1", "bench-1"));
        assert_ne!(a, created_id("log_set/set", "mcp:1", "bench-2"));
    }

    #[test]
    fn request_ids_and_days() {
        assert!(is_request_id("2026-12-24_bench-1"));
        for bad in ["", "a b", "x/y", &"a".repeat(65), "é"] {
            assert!(!is_request_id(bad), "{bad:?}");
        }
        assert!(day_near("2026-12-24", T0));
        assert!(day_near("2026-12-23", T0));
        assert!(day_near("2026-12-25", T0));
        assert!(!day_near("2026-12-22", T0));
        assert!(!day_near("2026-12-26", T0));
        assert!(!day_near("24.12.2026", T0));
        assert_eq!(utc_time(T0 + 61_000), "2026-12-24 10:01:01 UTC");
    }
}
