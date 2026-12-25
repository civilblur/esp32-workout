use super::days::Day;
use super::{History, Range, span, week_starts};
use serde::Serialize;
use std::collections::BTreeMap;

/// The Contract's muscle group keys; anything else in the data is ignored.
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

#[derive(Debug, Default, Serialize)]
pub struct Sets {
    pub main: u32,
    pub helping: u32,
    /// The volume of the main sets only.
    pub volume_g: i64,
}

#[derive(Debug, Serialize)]
pub struct Week {
    pub start: Day,
    pub groups: BTreeMap<&'static str, Sets>,
}

#[derive(Debug, Serialize)]
pub struct MuscleGroups {
    pub range: Range,
    pub weeks: Vec<Week>,
}

fn key(name: &str) -> Option<&'static str> {
    GROUPS.iter().copied().find(|g| *g == name)
}

pub fn muscle_groups(h: &History, range: Range, today: Day) -> MuscleGroups {
    let (first, last) = span(h, range, today);
    let mut weeks: Vec<Week> = week_starts(h, range, today)
        .into_iter()
        .map(|start| Week {
            start,
            groups: BTreeMap::new(),
        })
        .collect();
    for s in h.sets.iter().filter(|s| s.day >= first && s.day <= last) {
        let Some(ex) = h.exercises.get(&s.exercise_id) else {
            continue;
        };
        let idx = ((s.day.week_start().0 - first.0) / 7) as usize;
        let Some(week) = weeks.get_mut(idx) else {
            continue;
        };
        let primary = ex.primary.as_deref().and_then(key);
        if let Some(p) = primary {
            let sets = week.groups.entry(p).or_default();
            sets.main += 1;
            sets.volume_g = sets.volume_g.saturating_add(ex.set_volume_g(s));
        }
        let mut seen = Vec::new();
        for g in ex.secondary.iter().filter_map(|g| key(g)) {
            if Some(g) != primary && !seen.contains(&g) {
                seen.push(g);
                week.groups.entry(g).or_default().helping += 1;
            }
        }
    }
    MuscleGroups { range, weeks }
}
