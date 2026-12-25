use super::days::Day;
use super::history::{CountedSet, History};
use super::{Range, span};
use serde::Serialize;
use std::cmp::Reverse;
use std::collections::BTreeMap;

/// Above this many points a series groups by calendar month (R21).
pub const MAX_POINTS: usize = 100;

#[derive(Debug, Serialize)]
pub struct Last {
    pub day: Day,
    pub weight_g: i64,
    pub reps: i64,
}

#[derive(Debug, Serialize)]
pub struct ListEntry {
    pub exercise_id: String,
    pub name: String,
    pub sessions: usize,
    pub last: Option<Last>,
}

#[derive(Debug, Serialize)]
pub struct ExerciseList {
    pub range: Range,
    pub exercises: Vec<ListEntry>,
}

#[derive(Debug, Serialize)]
pub struct Point {
    pub day: Day,
    pub weight_g: i64,
    pub reps: i64,
    pub volume_g: i64,
    pub best: bool,
    /// The point's session; `None` for a month, which has several.
    pub session_id: Option<String>,
}

#[derive(Debug, Serialize)]
pub struct ExerciseSeries {
    pub exercise_id: String,
    pub name: String,
    pub range: Range,
    pub sessions: usize,
    pub bucket: &'static str,
    pub points: Vec<Point>,
}

/// One session of one exercise.
struct SessionTop {
    day: Day,
    first_logged_ms: i64,
    session_id: String,
    top: (i64, i64, i64), // weight_g, reps, logged_at_ms of the top set
    volume_g: i64,
    best: bool,
}

/// Highest weight, then more reps, then earlier logging.
fn is_better(a: &CountedSet, b: &CountedSet) -> bool {
    // `Reverse`, not negation: `logged_at_ms` is whatever a device sent, `i64::MIN` included.
    (a.weight_g, a.reps, Reverse(a.logged_at_ms)) > (b.weight_g, b.reps, Reverse(b.logged_at_ms))
}

/// Every session of the exercise in time order (R46), with bests marked over all history (R22).
fn sessions_of(h: &History, id: &str) -> Vec<SessionTop> {
    let Some(ex) = h.exercises.get(id) else {
        return Vec::new();
    };
    let mut by_session: BTreeMap<&str, Vec<&CountedSet>> = BTreeMap::new();
    for s in h.sets.iter().filter(|s| s.exercise_id == id) {
        by_session.entry(&s.session_id).or_default().push(s);
    }
    let mut v: Vec<SessionTop> = by_session
        .into_iter()
        .map(|(sid, sets)| {
            let mut top = sets[0];
            for s in &sets[1..] {
                if is_better(s, top) {
                    top = s;
                }
            }
            SessionTop {
                day: top.day,
                first_logged_ms: sets.iter().map(|s| s.logged_at_ms).min().unwrap_or(0),
                session_id: sid.to_string(),
                top: (top.weight_g, top.reps, top.logged_at_ms),
                volume_g: sets
                    .iter()
                    .fold(0i64, |sum, s| sum.saturating_add(ex.set_volume_g(s))),
                best: false,
            }
        })
        .collect();
    v.sort_by(|a, b| {
        (a.day, a.first_logged_ms, &a.session_id).cmp(&(b.day, b.first_logged_ms, &b.session_id))
    });
    let mut heaviest: Option<i64> = None;
    for s in &mut v {
        s.best = heaviest.is_some_and(|m| s.top.0 > m);
        heaviest = Some(heaviest.map_or(s.top.0, |m| m.max(s.top.0)));
    }
    v
}

pub fn exercise_list(h: &History, range: Range, today: Day) -> ExerciseList {
    let (first, last) = span(h, range, today);
    let mut exercises: Vec<ListEntry> = h
        .exercises
        .iter()
        .filter_map(|(id, ex)| {
            let in_range: Vec<SessionTop> = sessions_of(h, id)
                .into_iter()
                .filter(|s| s.day >= first && s.day <= last)
                .collect();
            if ex.hidden && in_range.is_empty() {
                return None;
            }
            Some(ListEntry {
                exercise_id: id.clone(),
                name: ex.name.clone(),
                sessions: in_range.len(),
                last: in_range.last().map(|s| Last {
                    day: s.day,
                    weight_g: s.top.0,
                    reps: s.top.1,
                }),
            })
        })
        .collect();
    exercises.sort_by(|a, b| (&a.name, &a.exercise_id).cmp(&(&b.name, &b.exercise_id)));
    ExerciseList { range, exercises }
}

pub fn exercise_series(h: &History, id: &str, range: Range, today: Day) -> Option<ExerciseSeries> {
    let ex = h.exercises.get(id)?;
    let (first, last) = span(h, range, today);
    let sessions: Vec<SessionTop> = sessions_of(h, id)
        .into_iter()
        .filter(|s| s.day >= first && s.day <= last)
        .collect();
    let count = sessions.len();
    let monthly = count > MAX_POINTS;
    let points = if monthly {
        let mut months: BTreeMap<Day, Point> = BTreeMap::new();
        let mut tops: BTreeMap<Day, (i64, i64, i64)> = BTreeMap::new();
        for s in &sessions {
            let m = s.day.month_start();
            let top = tops.entry(m).or_insert(s.top);
            // Same order as a set: heavier, more reps, earlier.
            if (s.top.0, s.top.1, Reverse(s.top.2)) > (top.0, top.1, Reverse(top.2)) {
                *top = s.top;
            }
            let p = months.entry(m).or_insert(Point {
                day: m,
                weight_g: 0,
                reps: 0,
                volume_g: 0,
                best: false,
                session_id: None,
            });
            p.volume_g = p.volume_g.saturating_add(s.volume_g);
            p.best |= s.best;
        }
        months
            .into_iter()
            .map(|(m, mut p)| {
                let top = tops[&m];
                p.weight_g = top.0;
                p.reps = top.1;
                p
            })
            .collect()
    } else {
        sessions
            .iter()
            .map(|s| Point {
                day: s.day,
                weight_g: s.top.0,
                reps: s.top.1,
                volume_g: s.volume_g,
                best: s.best,
                session_id: Some(s.session_id.clone()),
            })
            .collect()
    };
    Some(ExerciseSeries {
        exercise_id: id.to_string(),
        name: ex.name.clone(),
        range,
        sessions: count,
        bucket: if monthly { "month" } else { "session" },
        points,
    })
}
