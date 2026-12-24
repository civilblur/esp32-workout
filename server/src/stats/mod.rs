//! Stats data points (R19–R22, R37, R45, R46): records are loaded per request and computed in Rust.

pub mod days;
pub mod exercises;
pub mod history;
pub mod muscle_groups;
pub mod training_days;

use days::Day;

pub use exercises::{ExerciseList, ExerciseSeries, exercise_list, exercise_series};
pub use history::History;
pub use muscle_groups::{MuscleGroups, muscle_groups};
pub use training_days::{TrainingDays, training_days};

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
pub(crate) fn week_starts(h: &History, range: Range, today: Day) -> Vec<Day> {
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
pub(crate) fn span(h: &History, range: Range, today: Day) -> (Day, Day) {
    let first = range.first_week(today, h.first_training_day());
    (first, today.week_start().plus(6))
}
