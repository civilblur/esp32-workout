//! Stats data points (R19–R22): `/api/v1/stats/...`, either auth. Parse, call `slices::stats`, map.

use super::AppState;
use super::extract::{PathParam, QueryParams};
use crate::api::auth::AnyAuth;
use crate::api::error::ApiError;
use crate::day::Day;
use crate::slices::stats::{ExerciseList, ExerciseSeries, MuscleGroups, Range, TrainingDays};
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;
use serde::Deserialize;

#[derive(Deserialize)]
pub struct StatsQuery {
    range: Option<String>,
    today: Option<String>,
}

fn bad(code: &'static str, detail: &str) -> ApiError {
    ApiError::new(StatusCode::BAD_REQUEST, code, detail)
}

/// The range (12 weeks when absent) and the day the stats end on (the server's date when absent).
fn parse(q: StatsQuery) -> Result<(Range, Option<Day>), ApiError> {
    let range = match q.range.as_deref() {
        None => Range::W12,
        Some(s) => {
            Range::parse(s).ok_or_else(|| bad("bad_range", "range is 4w, 12w, 6m, 1y or all"))?
        }
    };
    let today = match q.today.as_deref() {
        None => None,
        Some(s) => Some(Day::parse(s).ok_or_else(|| bad("bad_today", "today is YYYY-MM-DD"))?),
    };
    Ok((range, today))
}

pub async fn training_days(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<TrainingDays>, ApiError> {
    let (range, today) = parse(q)?;
    Ok(Json(state.slices.stats.training_days(range, today)?))
}

pub async fn muscle_groups(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<MuscleGroups>, ApiError> {
    let (range, today) = parse(q)?;
    Ok(Json(state.slices.stats.muscle_groups(range, today)?))
}

pub async fn exercises(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<ExerciseList>, ApiError> {
    let (range, today) = parse(q)?;
    Ok(Json(state.slices.stats.exercise_list(range, today)?))
}

pub async fn exercise(
    _auth: AnyAuth,
    State(state): State<AppState>,
    PathParam(id): PathParam<String>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<ExerciseSeries>, ApiError> {
    let (range, today) = parse(q)?;
    state
        .slices
        .stats
        .exercise_series(&id, range, today)?
        .map(Json)
        .ok_or_else(|| ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such exercise"))
}
