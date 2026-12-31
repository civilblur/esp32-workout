//! The in-memory index the projection decides from: the newest stored version of every record of the kinds it needs,
//! fed page by page from `records.changes`. `apply` replaces versions; `decide` runs rules L1–L7 (spec "The live
//! session state and the rules that decide it") without touching the database.

use super::model::{FUTURE_SLACK_MS, LastSet, LiveSessionView, MAX_TWINS, NextView, RestView};
use crate::ids::is_id;
use crate::protocol::PulledRecord;
use crate::rules::counted::{
    SetFields, is_readable_exercise, is_session_shown, session_day, set_fields,
};
use crate::slices::records::{MAX_ADD_MS, MAX_REST_S, MAX_VARIANTS, MIN_ADD_MS};
use serde_json::Value;
use std::collections::{BTreeSet, HashMap, HashSet};

const MINUTE_MS: i64 = 60_000;
const DEFAULT_GAP_MIN: i64 = 120;
/// Above every record id (lowercase hex): the end of a range of keys at one time.
const LAST_ID: &str = "~";

struct ExerciseInfo {
    readable: bool,
    hidden: bool,
    rest_s: i64,
}

#[derive(Clone)]
struct Item {
    exercise_id: String,
    sets: i64,
    rest_s: i64,
}

struct RoutineInfo {
    items: Vec<Item>,
    /// Where the variant block goes among `items`; none: at the end.
    block_at: Option<usize>,
    variants: Vec<Vec<Item>>,
}

impl RoutineInfo {
    /// The routine's exercises on that variant (0-based; out of range: none), as `get_session_items` and
    /// `sessionItems`.
    fn session_items(&self, variant_index: i64) -> Vec<Item> {
        let mut items = self.items.clone();
        if let Some(block) = usize::try_from(variant_index)
            .ok()
            .and_then(|i| self.variants.get(i))
        {
            let at = self.block_at.unwrap_or(items.len()).min(items.len());
            items.splice(at..at, block.iter().cloned());
        }
        items
    }
}

struct SessionInfo {
    routine_id: Option<String>,
    variant: Option<i64>,
    started_at_ms: i64,
    hidden: bool,
    changed_at_ms: i64,
    has_day: bool,
    /// The legacy `rest`: `(set_id, ends_at_ms)`.
    rest: Option<(String, i64)>,
}

struct SetInfo {
    fields: Option<SetFields>,
    hidden: bool,
    changed_at_ms: i64,
}

struct RestChangeInfo {
    set_id: Option<String>,
    add_ms: i64,
    hidden: bool,
}

type Key = (i64, String);

/// A row for L5: exercise id, sets done (the group's), sets planned, hidden (or unknown).
pub type Row = (String, i64, i64, bool);

/// L5: the last set's exercise while its row is open, else the first open row (open: not hidden, fewer done than
/// planned); none when no row is open.
pub fn find_next(rows: &[Row], last_exercise_id: &str) -> Option<String> {
    let is_open = |r: &&Row| !r.3 && r.1 < r.2;
    rows.iter()
        .filter(is_open)
        .find(|r| r.0 == last_exercise_id)
        .or_else(|| rows.iter().find(is_open))
        .map(|r| r.0.clone())
}

#[derive(Default)]
pub struct LiveIndex {
    exercises: HashMap<String, ExerciseInfo>,
    routines: HashMap<String, RoutineInfo>,
    sessions: HashMap<String, SessionInfo>,
    sets: HashMap<String, SetInfo>,
    /// Unhidden sets with their fields, by (`logged_at_ms`, id) (L2).
    order: BTreeSet<Key>,
    by_session: HashMap<String, BTreeSet<Key>>,
    rest_changes: HashMap<String, RestChangeInfo>,
    by_set: HashMap<String, HashSet<String>>,
    /// The newest unhidden `settings` record: `(changed_at_ms, session_gap_min)`.
    gap: Option<(i64, i64)>,
}

fn int(v: &Value, key: &str) -> Option<i64> {
    v.get(key).and_then(Value::as_i64)
}

/// What a routine item or an exercise without the key reads as, on every device and in `training`.
const DEFAULT_SETS: i64 = 3;
const DEFAULT_REST_S: i64 = 90;

/// A rest in seconds, cut to what the records rules accept (0–600); absent: 90.
fn rest_s(v: &Value) -> i64 {
    int(v, "rest_s")
        .unwrap_or(DEFAULT_REST_S)
        .clamp(0, MAX_REST_S)
}

fn text(v: &Value, key: &str) -> Option<String> {
    v.get(key).and_then(Value::as_str).map(str::to_string)
}

fn item(v: &Value) -> Option<Item> {
    Some(Item {
        exercise_id: text(v, "exercise_id")?,
        sets: int(v, "sets").unwrap_or(DEFAULT_SETS),
        rest_s: rest_s(v),
    })
}

fn routine(data: &Value) -> RoutineInfo {
    let mut items = Vec::new();
    let mut block_at = None;
    for v in data
        .get("items")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
    {
        if v.get("variant_block") == Some(&Value::Bool(true)) {
            block_at.get_or_insert(items.len());
        } else if let Some(i) = item(v) {
            items.push(i);
        }
    }
    let variants = data
        .get("variants")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .map(|list| {
            list.as_array()
                .into_iter()
                .flatten()
                .filter_map(item)
                .collect()
        })
        .collect();
    RoutineInfo {
        items,
        block_at,
        variants,
    }
}

impl LiveIndex {
    /// Puts each record's version over the one held (the store keeps one version per id: the winner).
    pub fn apply(&mut self, records: &[PulledRecord]) {
        for p in records {
            let r = &p.record;
            match r.kind.as_str() {
                "exercise" => {
                    self.exercises.insert(
                        r.id.clone(),
                        ExerciseInfo {
                            readable: is_readable_exercise(&r.data),
                            hidden: r.hidden,
                            rest_s: rest_s(&r.data),
                        },
                    );
                }
                "routine" => {
                    self.routines.insert(r.id.clone(), routine(&r.data));
                }
                "session" => {
                    let rest = r
                        .data
                        .get("rest")
                        .and_then(|v| Some((text(v, "set_id")?, int(v, "ends_at_ms")?)));
                    self.sessions.insert(
                        r.id.clone(),
                        SessionInfo {
                            routine_id: text(&r.data, "routine_id").filter(|id| is_id(id)),
                            variant: int(&r.data, "variant")
                                .filter(|v| (1..=MAX_VARIANTS as i64).contains(v)),
                            // Absent: 0, as the board and the web read it.
                            started_at_ms: int(&r.data, "started_at_ms").unwrap_or(0),
                            hidden: r.hidden,
                            changed_at_ms: r.changed_at_ms,
                            has_day: session_day(&r.data).is_some(),
                            rest,
                        },
                    );
                }
                "set" => self.put_set(&r.id, r.hidden, r.changed_at_ms, &r.data),
                "rest_change" => self.put_rest_change(&r.id, r.hidden, &r.data),
                "settings" if !r.hidden => {
                    let gap = int(&r.data, "session_gap_min")
                        .filter(|m| *m > 0)
                        .unwrap_or(DEFAULT_GAP_MIN);
                    if self.gap.is_none_or(|(at, _)| r.changed_at_ms >= at) {
                        self.gap = Some((r.changed_at_ms, gap));
                    }
                }
                _ => {}
            }
        }
    }

    fn put_set(&mut self, id: &str, hidden: bool, changed_at_ms: i64, data: &Value) {
        if let Some(old) = self.sets.remove(id)
            && let Some(f) = old.fields
        {
            let key = (f.logged_at_ms, id.to_string());
            self.order.remove(&key);
            if let Some(keys) = self.by_session.get_mut(&f.session_id) {
                keys.remove(&key);
            }
        }
        let fields = set_fields(data, changed_at_ms);
        if let (false, Some(f)) = (hidden, &fields) {
            let key = (f.logged_at_ms, id.to_string());
            self.order.insert(key.clone());
            self.by_session
                .entry(f.session_id.clone())
                .or_default()
                .insert(key);
        }
        self.sets.insert(
            id.to_string(),
            SetInfo {
                fields,
                hidden,
                changed_at_ms,
            },
        );
    }

    fn put_rest_change(&mut self, id: &str, hidden: bool, data: &Value) {
        if let Some(old) = self.rest_changes.remove(id)
            && let Some(set_id) = old.set_id
            && let Some(ids) = self.by_set.get_mut(&set_id)
        {
            ids.remove(id);
        }
        // Without a whole `add_ms` the change is none, on every device (a whole one is clamped).
        let Some(add_ms) = int(data, "add_ms") else {
            return;
        };
        let set_id = text(data, "set_id");
        if let Some(s) = &set_id {
            self.by_set
                .entry(s.clone())
                .or_default()
                .insert(id.to_string());
        }
        self.rest_changes.insert(
            id.to_string(),
            RestChangeInfo {
                set_id,
                add_ms: add_ms.clamp(MIN_ADD_MS, MAX_ADD_MS),
                hidden,
            },
        );
    }

    pub fn gap_ms(&self) -> i64 {
        self.gap
            .map_or(DEFAULT_GAP_MIN, |(_, g)| g)
            .saturating_mul(MINUTE_MS)
    }

    fn set(&self, id: &str) -> Option<&SetFields> {
        self.sets
            .get(id)
            .filter(|s| !s.hidden)
            .and_then(|s| s.fields.as_ref())
    }

    /// Whether the session's sets count: it has a day and is seen (GLOSSARY "Counted").
    fn is_session_counted(&self, session_id: &str) -> bool {
        let Some(s) = self.sessions.get(session_id) else {
            return false;
        };
        if !s.has_day {
            return false;
        }
        let newest = || {
            self.by_session
                .get(session_id)?
                .iter()
                .filter(|(_, id)| self.can_count(id))
                .map(|(_, id)| self.sets[id].changed_at_ms)
                .max()
        };
        is_session_shown(
            s.hidden,
            s.changed_at_ms,
            if s.hidden { newest() } else { None },
        )
    }

    /// The set counts but for its session: unhidden, its fields, a readable exercise.
    fn can_count(&self, set_id: &str) -> bool {
        self.set(set_id).is_some_and(|f| {
            self.exercises
                .get(&f.exercise_id)
                .is_some_and(|e| e.readable)
        })
    }

    fn is_counted(&self, set_id: &str) -> bool {
        self.can_count(set_id)
            && self
                .set(set_id)
                .is_some_and(|f| self.is_session_counted(&f.session_id))
    }

    /// The earliest set not yet a candidate for being too far ahead of `now_ms` (L1): when it becomes one.
    pub fn next_candidate_at(&self, now_ms: i64) -> Option<i64> {
        self.order
            .range(
                (
                    now_ms.saturating_add(FUTURE_SLACK_MS).saturating_add(1),
                    String::new(),
                )..,
            )
            .next()
            .map(|(at, _)| at.saturating_sub(FUTURE_SLACK_MS))
    }

    /// Rules L1–L7 at `now_ms`.
    pub fn decide(&self, now_ms: i64) -> Option<LiveSessionView> {
        let gap = self.gap_ms();
        let latest = now_ms.saturating_add(FUTURE_SLACK_MS);
        let candidates = || self.order.range(..=(latest, LAST_ID.to_string())).rev();
        // L1, L2: the newest candidate set that counts.
        let (last_at, last_id) = candidates().find(|(_, id)| self.is_counted(id))?;
        if now_ms >= last_at.saturating_add(gap) {
            return None;
        }
        let last = self.set(last_id)?;
        let running_id = &last.session_id;
        let running = self.sessions.get(running_id)?;

        // L1: twins, from the sessions with a candidate set inside the running span's reach.
        let span_of = |session_id: &str| -> Option<(i64, i64)> {
            let s = self.sessions.get(session_id)?;
            let last = self
                .by_session
                .get(session_id)?
                .range(..=(latest, LAST_ID.to_string()))
                .rev()
                .find(|(_, id)| self.is_counted(id))?;
            Some((s.started_at_ms, last.0.saturating_add(gap)))
        };
        let (run_start, run_end) = span_of(running_id)?;
        // The scan stops a gap before the running session's first set too: a start far in the past (an approximate
        // clock, a hand write) must not walk the whole history. Every side stops at the same place.
        let run_first = self.by_session[running_id]
            .range(..=(latest, LAST_ID.to_string()))
            .find(|(_, id)| self.is_counted(id))
            .map_or(*last_at, |(at, _)| *at);
        let floor = run_start.max(run_first.saturating_sub(gap));
        let mut group: Vec<&String> = vec![running_id];
        let mut seen: HashSet<&String> = HashSet::from([running_id]);
        for (at, id) in candidates() {
            if at.saturating_add(gap) < floor {
                break;
            }
            let Some(f) = self.set(id) else { continue };
            if !seen.insert(&f.session_id) {
                continue;
            }
            let Some(s) = self.sessions.get(&f.session_id) else {
                continue;
            };
            if s.routine_id != running.routine_id || !self.is_session_counted(&f.session_id) {
                continue;
            }
            if let Some((start, end)) = span_of(&f.session_id)
                && start <= run_end
                && run_start <= end
            {
                group.push(&f.session_id);
            }
        }
        let started = |id: &String| (self.sessions[id].started_at_ms, id.clone());
        group.sort_by_key(|id| started(id));
        let canonical_id = group[0];
        let canonical = &self.sessions[canonical_id];
        let mut twins: Vec<String> = group[1..].iter().map(|id| (*id).clone()).collect();
        if twins.len() > MAX_TWINS {
            twins.drain(..twins.len() - MAX_TWINS);
        }

        // Sets done by exercise, over the group's counted candidate sets.
        let mut done: HashMap<&str, i64> = HashMap::new();
        for id in &group {
            for (_, set_id) in self
                .by_session
                .get(*id)
                .into_iter()
                .flatten()
                .filter(|(at, _)| *at <= latest)
            {
                if self.is_counted(set_id) {
                    *done
                        .entry(self.set(set_id).map_or("", |f| f.exercise_id.as_str()))
                        .or_default() += 1;
                }
            }
        }

        let variant_index = canonical.variant.map_or(-1, |v| v - 1);
        let routine = canonical
            .routine_id
            .as_ref()
            .and_then(|id| self.routines.get(id));
        let items = routine
            .map(|r| r.session_items(variant_index))
            .unwrap_or_default();

        // L3: the rest.
        let rest_s = items
            .iter()
            .find(|i| i.exercise_id == last.exercise_id)
            .or_else(|| {
                routine?
                    .variants
                    .iter()
                    .flatten()
                    .find(|i| i.exercise_id == last.exercise_id)
            })
            .map(|i| i.rest_s)
            .or_else(|| self.exercises.get(&last.exercise_id).map(|e| e.rest_s))
            .unwrap_or(0);
        let added: i64 = self
            .by_set
            .get(last_id)
            .into_iter()
            .flatten()
            .filter_map(|id| self.rest_changes.get(id))
            .filter(|c| !c.hidden)
            .map(|c| c.add_ms)
            .fold(0i64, i64::saturating_add);
        let legacy = running
            .rest
            .as_ref()
            .filter(|(set_id, _)| set_id == last_id)
            .map(|(_, end)| *end);
        let end = last_at
            .saturating_add(rest_s.saturating_mul(1000))
            .saturating_add(added)
            .max(legacy.unwrap_or(i64::MIN));
        let rest = (end > *last_at).then(|| RestView {
            set_id: last_id.clone(),
            ends_at_ms: end,
            total_ms: end.saturating_sub(*last_at),
        });

        // L5: next.
        let done_of = |e: &str| done.get(e).copied().unwrap_or(0);
        let next = if routine.is_some() {
            let rows: Vec<Row> = items
                .iter()
                .map(|i| {
                    let hidden = self.exercises.get(&i.exercise_id).is_none_or(|e| e.hidden);
                    (
                        i.exercise_id.clone(),
                        done_of(&i.exercise_id),
                        i.sets,
                        hidden,
                    )
                })
                .collect();
            find_next(&rows, &last.exercise_id)
        } else {
            Some(last.exercise_id.clone())
        };

        Some(LiveSessionView {
            id: canonical_id.clone(),
            twins,
            routine_id: canonical.routine_id.clone(),
            variant: canonical.variant,
            started_at_ms: canonical.started_at_ms,
            ends_at_ms: last_at.saturating_add(gap),
            last_set: LastSet {
                id: last_id.clone(),
                exercise_id: last.exercise_id.clone(),
                logged_at_ms: *last_at,
            },
            rest,
            next: next.map(|e| NextView {
                set_no: done_of(&e).saturating_add(1),
                exercise_id: e,
            }),
        })
    }
}
