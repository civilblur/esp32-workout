//! The read views: records parsed leniently, as the web's `parseRecord` reads them, each with its `id` and
//! `change_no`.

use super::model::{self, Counted, SessionRec, SetRec, int, text};
use crate::day::Day;
use crate::ids::seed_id;
use crate::protocol::PulledRecord;
use serde::Serialize;
use serde_json::Value;
use std::collections::HashMap;

const GROUPS: [&str; 12] = [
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
const REST_ALARMS: [&str; 5] = ["off", "chime", "pulse", "bell", "triple_beep"];
const REST_ALARM_STOPS: [i64; 3] = [5, 10, 30];

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct ExerciseView {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub name: String,
    pub short: Option<String>,
    pub primary: Option<String>,
    pub secondary: Vec<String>,
    pub equipment: String,
    pub dumbbells: Option<i64>,
    pub weight_g: i64,
    pub sets: i64,
    pub reps: i64,
    pub rest_s: i64,
    pub note: String,
    pub how: String,
}

fn is_group(v: &Value) -> Option<String> {
    v.as_str()
        .filter(|g| GROUPS.contains(g))
        .map(str::to_string)
}

fn exercise_view(p: &PulledRecord) -> ExerciseView {
    let d = &p.record.data;
    ExerciseView {
        id: p.record.id.clone(),
        change_no: p.change_no,
        hidden: p.record.hidden,
        name: text(d, "name").unwrap_or("").to_string(),
        short: text(d, "short").map(str::to_string),
        primary: d.get("primary").and_then(is_group),
        secondary: d
            .get("secondary")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(is_group).collect())
            .unwrap_or_default(),
        equipment: text(d, "equipment")
            .filter(|e| EQUIPMENT.contains(e))
            .unwrap_or("machine")
            .to_string(),
        dumbbells: int(d, "dumbbells").filter(|n| (1..=10).contains(n)),
        weight_g: int(d, "weight_g").unwrap_or(0),
        sets: int(d, "sets").unwrap_or(3),
        reps: int(d, "reps").unwrap_or(10),
        rest_s: int(d, "rest_s").unwrap_or(90),
        note: text(d, "note").unwrap_or("").to_string(),
        how: text(d, "how").unwrap_or("").to_string(),
    }
}

/// By name, then id.
pub fn exercises(records: &[PulledRecord], include_hidden: bool) -> Vec<ExerciseView> {
    let mut out: Vec<ExerciseView> = records
        .iter()
        .filter(|p| include_hidden || !p.record.hidden)
        .map(exercise_view)
        .collect();
    out.sort_by(|a, b| a.name.cmp(&b.name).then_with(|| a.id.cmp(&b.id)));
    out
}

/// A routine's item: an exercise with its numbers and the exercise's name, or the variant block.
#[derive(Debug, Clone, Serialize, PartialEq)]
#[serde(untagged)]
pub enum ItemView {
    Exercise {
        exercise_id: String,
        exercise_name: Option<String>,
        sets: i64,
        reps: i64,
        rest_s: i64,
    },
    Block {
        variant_block: bool,
    },
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct RoutineView {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub name: String,
    pub short: Option<String>,
    #[serde(rename = "type")]
    pub kind: String,
    pub note: String,
    pub items: Vec<ItemView>,
    pub variants: Vec<Vec<ItemView>>,
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct RotationView {
    pub id: String,
    pub change_no: i64,
    pub routine_ids: Vec<String>,
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct RoutinesView {
    pub routines: Vec<RoutineView>,
    pub rotation: Option<RotationView>,
}

/// An item as the web reads it: an exercise item needs `exercise_id`; the block only where `block` is allowed.
fn item(v: &Value, names: &HashMap<&str, &str>, block: bool) -> Option<ItemView> {
    if block && v.get("variant_block") == Some(&Value::Bool(true)) {
        return Some(ItemView::Block {
            variant_block: true,
        });
    }
    let id = text(v, "exercise_id").filter(|s| !s.is_empty())?;
    Some(ItemView::Exercise {
        exercise_id: id.to_string(),
        exercise_name: names.get(id).map(|n| n.to_string()),
        sets: int(v, "sets").unwrap_or(3),
        reps: int(v, "reps").unwrap_or(10),
        rest_s: int(v, "rest_s").unwrap_or(90),
    })
}

fn names(exercises: &[PulledRecord]) -> HashMap<&str, &str> {
    exercises
        .iter()
        .filter_map(|p| Some((p.record.id.as_str(), text(&p.record.data, "name")?)))
        .collect()
}

pub fn routines(
    exercises: &[PulledRecord],
    routines: &[PulledRecord],
    rotations: &[PulledRecord],
    include_hidden: bool,
) -> RoutinesView {
    let names = names(exercises);
    let list = |v: Option<&Value>| v.and_then(Value::as_array).cloned().unwrap_or_default();
    let mut out: Vec<RoutineView> = routines
        .iter()
        .filter(|p| include_hidden || !p.record.hidden)
        .map(|p| {
            let d = &p.record.data;
            RoutineView {
                id: p.record.id.clone(),
                change_no: p.change_no,
                hidden: p.record.hidden,
                name: text(d, "name").unwrap_or("").to_string(),
                short: text(d, "short").map(str::to_string),
                kind: text(d, "type").unwrap_or("").to_string(),
                note: text(d, "note").unwrap_or("").to_string(),
                items: list(d.get("items"))
                    .iter()
                    .filter_map(|i| item(i, &names, true))
                    .collect(),
                // An empty variant stays: variants are numbered.
                variants: list(d.get("variants"))
                    .iter()
                    .map(|l| {
                        list(Some(l))
                            .iter()
                            .filter_map(|i| item(i, &names, false))
                            .collect()
                    })
                    .collect(),
            }
        })
        .collect();
    out.sort_by(|a, b| a.name.cmp(&b.name).then_with(|| a.id.cmp(&b.id)));
    let main = seed_id("rotation", "main");
    let rotation = rotations
        .iter()
        .find(|p| p.record.id == main)
        .map(|p| RotationView {
            id: p.record.id.clone(),
            change_no: p.change_no,
            routine_ids: list(p.record.data.get("routine_ids"))
                .iter()
                .filter_map(|v| v.as_str().map(str::to_string))
                .collect(),
        });
    RoutinesView {
        routines: out,
        rotation,
    }
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct SessionView {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub day: Option<String>,
    pub started_at_ms: Option<i64>,
    pub routine_id: Option<String>,
    pub routine_name: Option<String>,
    pub variant: Option<i64>,
    /// Its shown sets.
    pub set_count: usize,
    pub running: bool,
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct SetView {
    pub id: String,
    pub change_no: i64,
    pub hidden: bool,
    pub exercise_id: String,
    pub exercise_name: Option<String>,
    pub set_no: i64,
    pub weight_g: i64,
    pub reps: i64,
    pub logged_at_ms: i64,
    pub corrects: Option<String>,
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct SessionDetail {
    pub session: SessionView,
    pub sets: Vec<SetView>,
}

/// Everything a session view needs, loaded under one lock.
pub struct All {
    exercises: Vec<PulledRecord>,
    routines: Vec<PulledRecord>,
    sessions: Vec<SessionRec>,
    sets: Vec<SetRec>,
    settings: Vec<PulledRecord>,
}

impl All {
    pub fn new(
        exercises: Vec<PulledRecord>,
        routines: Vec<PulledRecord>,
        sessions: Vec<PulledRecord>,
        sets: Vec<PulledRecord>,
        settings: Vec<PulledRecord>,
    ) -> All {
        All {
            exercises,
            routines,
            sessions: sessions.iter().map(model::parse_session).collect(),
            sets: sets.iter().filter_map(model::parse_set).collect(),
            settings,
        }
    }

    fn running(&self, now_ms: i64) -> Option<String> {
        let counted = Counted::new(&self.exercises, &self.sessions, &self.sets);
        let gap = model::session_gap_min(main_settings(&self.settings).map(|p| &p.record.data));
        model::running_session(&self.sessions, &self.sets, &counted, gap, now_ms)
            .map(|r| r.session_id)
    }

    fn session_view(&self, s: &SessionRec, running: Option<&str>) -> SessionView {
        let routine_name = s.routine_id.as_deref().and_then(|id| {
            self.routines
                .iter()
                .find(|r| r.record.id == id)
                .and_then(|r| text(&r.record.data, "name"))
                .map(str::to_string)
        });
        SessionView {
            id: s.id.clone(),
            change_no: s.change_no,
            hidden: s.hidden,
            day: s.day.clone(),
            started_at_ms: s.started_at_ms,
            routine_id: s.routine_id.clone(),
            routine_name,
            variant: s.variant,
            set_count: self
                .sets
                .iter()
                .filter(|x| !x.hidden && x.session_id == s.id)
                .count(),
            running: running == Some(s.id.as_str()),
        }
    }
}

fn main_settings(settings: &[PulledRecord]) -> Option<&PulledRecord> {
    let main = seed_id("settings", "main");
    settings.iter().find(|p| p.record.id == main)
}

/// The dated sessions within the days, newest first (by start, then day), at most `limit`; hidden ones too, marked.
pub fn sessions(
    all: &All,
    now_ms: i64,
    from: Option<Day>,
    to: Option<Day>,
    limit: usize,
) -> Vec<SessionView> {
    let running = all.running(now_ms);
    let mut dated: Vec<&SessionRec> = all
        .sessions
        .iter()
        .filter(|s| {
            s.day
                .as_deref()
                .and_then(Day::parse)
                .is_some_and(|d| from.is_none_or(|f| d >= f) && to.is_none_or(|t| d <= t))
        })
        .collect();
    dated.sort_by(|a, b| {
        b.started_at_ms
            .cmp(&a.started_at_ms)
            .then_with(|| b.day.cmp(&a.day))
            .then_with(|| b.id.cmp(&a.id))
    });
    dated
        .into_iter()
        .take(limit)
        .map(|s| all.session_view(s, running.as_deref()))
        .collect()
}

/// One session (dated or not) with every set of it, hidden ones too, by `logged_at_ms`.
pub fn session(all: &All, id: &str, now_ms: i64) -> Option<SessionDetail> {
    let s = all.sessions.iter().find(|s| s.id == id)?;
    let running = all.running(now_ms);
    let names = names(&all.exercises);
    let mut sets: Vec<&SetRec> = all.sets.iter().filter(|x| x.session_id == id).collect();
    sets.sort_by(|a, b| {
        a.logged_at_ms
            .cmp(&b.logged_at_ms)
            .then_with(|| a.id.cmp(&b.id))
    });
    Some(SessionDetail {
        session: all.session_view(s, running.as_deref()),
        sets: sets
            .into_iter()
            .map(|x| SetView {
                id: x.id.clone(),
                change_no: x.change_no,
                hidden: x.hidden,
                exercise_id: x.exercise_id.clone(),
                exercise_name: names.get(x.exercise_id.as_str()).map(|n| n.to_string()),
                set_no: x.set_no,
                weight_g: x.weight_g,
                reps: x.reps,
                logged_at_ms: x.logged_at_ms,
                corrects: x.corrects.clone(),
            })
            .collect(),
    })
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct SettingsView {
    /// 0 when no settings record is stored (the defaults).
    pub change_no: i64,
    pub weekly_target: i64,
    pub remind_after_days: i64,
    pub heads_up_days: i64,
    pub session_gap_min: i64,
    pub rest_alarm: String,
    pub rest_alarm_stop_s: i64,
}

/// As the web's `parseRecord` reads `settings`: a value that does not read takes the default.
pub fn settings(records: &[PulledRecord]) -> SettingsView {
    let p = main_settings(records);
    let d = p.map(|p| &p.record.data);
    let whole = |key: &str, default: i64| d.and_then(|d| int(d, key)).unwrap_or(default);
    SettingsView {
        change_no: p.map_or(0, |p| p.change_no),
        weekly_target: d
            .and_then(|d| int(d, "weekly_target"))
            .filter(|n| *n > 0)
            .unwrap_or(2),
        remind_after_days: whole("remind_after_days", 3),
        heads_up_days: whole("heads_up_days", 1),
        session_gap_min: model::session_gap_min(d),
        rest_alarm: d
            .and_then(|d| text(d, "rest_alarm"))
            .filter(|a| REST_ALARMS.contains(a))
            .unwrap_or("chime")
            .to_string(),
        rest_alarm_stop_s: d
            .and_then(|d| int(d, "rest_alarm_stop_s"))
            .filter(|s| REST_ALARM_STOPS.contains(s))
            .unwrap_or(10),
    }
}
