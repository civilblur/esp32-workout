//! Web writes: `POST /api/v1/records` (W6). An edit in the web app becomes a record version the
//! server writes under its own writer id, later than every version it holds.

use super::AppState;
use super::extract::JsonBody;
use super::sync::{invalid, too_large};
use crate::api::error::ApiError;
use crate::protocol::{WebWriteRequest, WebWriteResponse};
use crate::slices::accounts::WebSession;
use crate::slices::records::WriteError;
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;

pub async fn write(
    auth: WebSession,
    State(state): State<AppState>,
    body: Result<JsonBody<WebWriteRequest>, ApiError>,
) -> Result<Json<WebWriteResponse>, ApiError> {
    let JsonBody(req) = body.map_err(too_large)?;
    // The owner checks the session again under its lock: the body was read after auth.
    match state.slices.records.write_web(&req, &auth) {
        Ok(reply) => Ok(Json(reply)),
        Err(e) => Err(write_error(e)),
    }
}

/// A records owner's refusal as the API's reply.
pub(super) fn write_error(e: WriteError) -> ApiError {
    let record = |index: usize, code: &'static str| {
        ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, "invalid_record", code).with_index(index)
    };
    match e {
        WriteError::Invalid(inv) => invalid(inv),
        WriteError::Unauthorized => ApiError::unauthorized(),
        WriteError::Stale { index } => ApiError::new(
            StatusCode::CONFLICT,
            "stale",
            "the record changed since it was read",
        )
        .with_index(index),
        WriteError::KindMismatch { index } => record(index, "kind_mismatch"),
        WriteError::LoggedRecord { index } => record(index, "logged_record"),
        WriteError::Refused(r) => ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, r.code, r.detail),
        WriteError::Store(e) => e.into(),
    }
}
