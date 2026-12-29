//! Stats data points (R19–R22): `/api/v1/stats/...`, either auth.

use super::AppState;
use super::extract::{PathParam, QueryParams};
use crate::api::auth::AnyAuth;
use crate::api::error::ApiError;
use crate::day::Day;
use crate::slices::stats::{self, History, Range};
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

/// Parses the query and loads the history; the store lock is released before any computing.
fn prepare(state: &AppState, q: StatsQuery) -> Result<(History, Range, Day), ApiError> {
    let range = match q.range.as_deref() {
        None => Range::W12,
        Some(s) => {
            Range::parse(s).ok_or_else(|| bad("bad_range", "range is 4w, 12w, 6m, 1y or all"))?
        }
    };
    let today = match q.today.as_deref() {
        None => Day::from_ms_utc(state.clock.now_ms()),
        Some(s) => Day::parse(s).ok_or_else(|| bad("bad_today", "today is YYYY-MM-DD"))?,
    };
    let history = History::load(&state.records)?;
    Ok((history, range, today))
}

pub async fn training_days(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<stats::TrainingDays>, ApiError> {
    let (h, range, today) = prepare(&state, q)?;
    Ok(Json(stats::training_days(&h, range, today)))
}

pub async fn muscle_groups(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<stats::MuscleGroups>, ApiError> {
    let (h, range, today) = prepare(&state, q)?;
    Ok(Json(stats::muscle_groups(&h, range, today)))
}

pub async fn exercises(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<stats::ExerciseList>, ApiError> {
    let (h, range, today) = prepare(&state, q)?;
    Ok(Json(stats::exercise_list(&h, range, today)))
}

pub async fn exercise(
    _auth: AnyAuth,
    State(state): State<AppState>,
    PathParam(id): PathParam<String>,
    QueryParams(q): QueryParams<StatsQuery>,
) -> Result<Json<stats::ExerciseSeries>, ApiError> {
    let (h, range, today) = prepare(&state, q)?;
    stats::exercise_series(&h, &id, range, today)
        .map(Json)
        .ok_or_else(|| ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such exercise"))
}
