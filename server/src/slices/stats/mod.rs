//! Stats data points (R19–R22, R37, R45, R46): records are loaded per request (four kinds through one
//! `records.all_of_kinds`, so one lock) and computed in Rust after the lock is let go. No tables.

mod exercises;
mod history;
mod muscle_groups;
mod training_days;

use crate::clock::Clock;
use crate::day::Day;
use crate::slices::db::StoreError;
use crate::slices::records::Records;
use history::History;
use std::sync::Arc;

pub use exercises::{ExerciseList, ExerciseSeries};
pub use history::is_readable_exercise;
pub use muscle_groups::MuscleGroups;
pub use training_days::TrainingDays;

pub struct Stats {
    records: Arc<Records>,
    clock: Arc<dyn Clock>,
}

impl Stats {
    pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Stats {
        Stats { records, clock }
    }

    /// `today` given, or the server's UTC date.
    fn load(&self, today: Option<Day>) -> Result<(History, Day), StoreError> {
        let today = today.unwrap_or_else(|| Day::from_ms_utc(self.clock.now_ms()));
        Ok((History::load(&self.records)?, today))
    }

    pub fn training_days(
        &self,
        range: Range,
        today: Option<Day>,
    ) -> Result<TrainingDays, StoreError> {
        let (h, today) = self.load(today)?;
        Ok(training_days::training_days(&h, range, today))
    }

    pub fn muscle_groups(
        &self,
        range: Range,
        today: Option<Day>,
    ) -> Result<MuscleGroups, StoreError> {
        let (h, today) = self.load(today)?;
        Ok(muscle_groups::muscle_groups(&h, range, today))
    }

    pub fn exercise_list(
        &self,
        range: Range,
        today: Option<Day>,
    ) -> Result<ExerciseList, StoreError> {
        let (h, today) = self.load(today)?;
        Ok(exercises::exercise_list(&h, range, today))
    }

    /// `None` when no exercise has this id.
    pub fn exercise_series(
        &self,
        id: &str,
        range: Range,
        today: Option<Day>,
    ) -> Result<Option<ExerciseSeries>, StoreError> {
        let (h, today) = self.load(today)?;
        Ok(exercises::exercise_series(&h, id, range, today))
    }
}

/// The most weeks `all` covers (10 years), so a bad date in a record or query can't make a huge reply.
const MAX_WEEKS: i32 = 520;

#[derive(Copy, Clone, Debug, PartialEq, Eq)]
pub enum Range {
    W4,
    W12,
    M6,
    Y1,
    All,
}

impl Range {
    pub fn parse(s: &str) -> Option<Range> {
        Some(match s {
            "4w" => Range::W4,
            "12w" => Range::W12,
            "6m" => Range::M6,
            "1y" => Range::Y1,
            "all" => Range::All,
            _ => return None,
        })
    }

    pub fn as_str(self) -> &'static str {
        match self {
            Range::W4 => "4w",
            Range::W12 => "12w",
            Range::M6 => "6m",
            Range::Y1 => "1y",
            Range::All => "all",
        }
    }

    /// The Monday of the range's first week; the range ends with the current week (R21).
    pub fn first_week(self, today: Day, first_training_day: Option<Day>) -> Day {
        let this_week = today.week_start();
        let weeks = match self {
            Range::W4 => 4,
            Range::W12 => 12,
            Range::M6 => 26,
            Range::Y1 => 52,
            Range::All => {
                let oldest = this_week.plus(-7 * (MAX_WEEKS - 1));
                return first_training_day
                    .map_or(this_week, |d| d.week_start().clamp(oldest, this_week));
            }
        };
        this_week.plus(-7 * (weeks - 1))
    }
}

impl serde::Serialize for Range {
    fn serialize<S: serde::Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(self.as_str())
    }
}

/// The Mondays of every week in the range, oldest first.
pub(super) fn week_starts(h: &History, range: Range, today: Day) -> Vec<Day> {
    let first = range.first_week(today, h.first_training_day());
    let last = today.week_start();
    let mut v = Vec::new();
    let mut w = first;
    while w <= last {
        v.push(w);
        w = w.plus(7);
    }
    v
}

/// The first and last day of the range.
pub(super) fn span(h: &History, range: Range, today: Day) -> (Day, Day) {
    let first = range.first_week(today, h.first_training_day());
    (first, today.week_start().plus(6))
}
