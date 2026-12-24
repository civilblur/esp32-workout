use super::days::Day;
use super::{History, Range, week_starts};
use serde::Serialize;

#[derive(Debug, Serialize)]
pub struct Week {
    pub start: Day,
    pub count: usize,
    pub fulfilled: bool,
    pub days: Vec<Day>,
}

#[derive(Debug, Serialize)]
pub struct TrainingDays {
    pub range: Range,
    pub target: i64,
    pub weeks: Vec<Week>,
}

pub fn training_days(h: &History, range: Range, today: Day) -> TrainingDays {
    let all = h.training_day_set();
    let weeks = week_starts(h, range, today)
        .into_iter()
        .map(|start| {
            let days: Vec<Day> = all.range(start..=start.plus(6)).copied().collect();
            Week {
                start,
                count: days.len(),
                fulfilled: days.len() as i64 >= h.weekly_target,
                days,
            }
        })
        .collect();
    TrainingDays {
        range,
        target: h.weekly_target,
        weeks,
    }
}
