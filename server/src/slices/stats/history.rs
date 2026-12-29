//! The records stats read, parsed leniently (R8, R22).

use super::muscle_groups::GROUPS;
use crate::day::Day;
use crate::slices::db::StoreError;
use crate::slices::records::Records;
use serde_json::Value;
use std::collections::{BTreeSet, HashMap, HashSet};

pub const DEFAULT_TARGET: i64 = 2;

const EQUIPMENT: [&str; 4] = ["dumbbell", "barbell", "bodyweight", "machine"];

#[derive(Debug, Clone)]
pub struct ExerciseInfo {
    pub name: String,
    pub primary: Option<String>,
    pub secondary: Vec<String>,
    pub equipment: Option<String>,
    pub dumbbells: Option<i64>,
    pub hidden: bool,
}

impl ExerciseInfo {
    /// How many weights one rep lifts (R45).
    pub fn multiplier(&self) -> i64 {
        match self.dumbbells {
            Some(n) if n > 0 => n,
            _ if self.equipment.as_deref() == Some("dumbbell") => 2,
            _ => 1,
        }
    }

    /// One set's volume (R45). Weights and reps are whatever a device sent: saturate, never wrap.
    pub fn set_volume_g(&self, set: &CountedSet) -> i64 {
        set.weight_g
            .saturating_mul(set.reps)
            .saturating_mul(self.multiplier())
    }
}

/// A set that counts (R22).
#[derive(Debug, Clone)]
pub struct CountedSet {
    pub exercise_id: String,
    pub session_id: String,
    pub day: Day,
    pub weight_g: i64,
    pub reps: i64,
    pub logged_at_ms: i64,
}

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

pub struct History {
    pub exercises: HashMap<String, ExerciseInfo>,
    pub sets: Vec<CountedSet>,
    pub weekly_target: i64,
}

fn int(v: &Value, key: &str) -> Option<i64> {
    v.get(key).and_then(Value::as_i64)
}

fn text(v: &Value, key: &str) -> Option<String> {
    v.get(key).and_then(Value::as_str).map(str::to_string)
}

impl History {
    pub fn load(records: &Records) -> Result<History, StoreError> {
        let [exercise_records, session_records, set_records, settings] =
            records.all_of_kinds(["exercise", "session", "set", "settings"])?;
        let record = |v: Vec<crate::protocol::PulledRecord>| -> Vec<_> {
            v.into_iter().map(|p| p.record).collect()
        };
        let (exercise_records, session_records, set_records, settings) = (
            record(exercise_records),
            record(session_records),
            record(set_records),
            record(settings),
        );

        let mut exercises = HashMap::new();
        for r in exercise_records {
            if !is_readable_exercise(&r.data) {
                continue;
            }
            let Some(name) = text(&r.data, "name") else {
                continue;
            };
            let secondary = r
                .data
                .get("secondary")
                .and_then(Value::as_array)
                .map(|a| {
                    a.iter()
                        .filter_map(|x| x.as_str().map(str::to_string))
                        .collect()
                })
                .unwrap_or_default();
            exercises.insert(
                r.id,
                ExerciseInfo {
                    name,
                    primary: text(&r.data, "primary"),
                    secondary,
                    equipment: text(&r.data, "equipment"),
                    dumbbells: int(&r.data, "dumbbells"),
                    hidden: r.hidden,
                },
            );
        }

        // session id → (day, hidden, changed_at_ms)
        let mut sessions = HashMap::new();
        for r in session_records {
            if let Some(day) = text(&r.data, "day").and_then(|d| Day::parse(&d)) {
                sessions.insert(r.id, (day, r.hidden, r.changed_at_ms));
            }
        }

        struct Raw {
            set: CountedSet,
            changed_at_ms: i64,
        }
        let mut raw = Vec::new();
        for r in set_records {
            if r.hidden {
                continue;
            }
            let (Some(session_id), Some(exercise_id)) =
                (text(&r.data, "session_id"), text(&r.data, "exercise_id"))
            else {
                continue;
            };
            let (Some(weight_g), Some(reps)) = (int(&r.data, "weight_g"), int(&r.data, "reps"))
            else {
                continue;
            };
            let Some(&(day, _, _)) = sessions.get(&session_id) else {
                continue;
            };
            if !exercises.contains_key(&exercise_id) {
                continue;
            }
            raw.push(Raw {
                set: CountedSet {
                    exercise_id,
                    session_id,
                    day,
                    weight_g,
                    reps,
                    logged_at_ms: int(&r.data, "logged_at_ms").unwrap_or(r.changed_at_ms),
                },
                changed_at_ms: r.changed_at_ms,
            });
        }

        // A hidden session is visible again when one of its sets changed later (spec "Deletes").
        let visible: HashSet<&String> = {
            let mut v: HashSet<&String> = sessions
                .iter()
                .filter(|(_, (_, hidden, _))| !hidden)
                .map(|(id, _)| id)
                .collect();
            for r in &raw {
                if let Some((_, true, changed)) = sessions.get(&r.set.session_id)
                    && r.changed_at_ms > *changed
                {
                    v.insert(&r.set.session_id);
                }
            }
            v
        };
        let sets = raw
            .iter()
            .filter(|r| visible.contains(&r.set.session_id))
            .map(|r| r.set.clone())
            .collect();

        let weekly_target = settings
            .iter()
            .filter(|r| !r.hidden)
            .max_by_key(|r| r.changed_at_ms)
            .and_then(|r| int(&r.data, "weekly_target"))
            .filter(|n| *n > 0)
            .unwrap_or(DEFAULT_TARGET);

        Ok(History {
            exercises,
            sets,
            weekly_target,
        })
    }

    /// Every day with a counted set, oldest first.
    pub fn training_day_set(&self) -> BTreeSet<Day> {
        self.sets.iter().map(|s| s.day).collect()
    }

    pub fn first_training_day(&self) -> Option<Day> {
        self.sets.iter().map(|s| s.day).min()
    }
}
