//! Web writes: `POST /api/v1/records` (W6). An edit in the web app becomes a record version the
//! server writes under its own writer id, later than every version it holds.

use super::AppState;
use super::extract::JsonBody;
use super::sync::{invalid, too_large};
use crate::api::error::ApiError;
use crate::auth::{AccountAuth, require_session};
use crate::protocol::{WebWriteRequest, WebWriteResponse};
use crate::slices::records::store::{self as records, WebWriteOutcome};
use crate::store::{db_id, server_writer};
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;

pub async fn write(
    auth: AccountAuth,
    State(state): State<AppState>,
    body: Result<JsonBody<WebWriteRequest>, ApiError>,
) -> Result<Json<WebWriteResponse>, ApiError> {
    let JsonBody(req) = body.map_err(too_large)?;
    req.validate().map_err(invalid)?;
    let now = state.clock.now_ms();
    // The session check (the body was read after auth), writer, db_id and the write under one lock, never held
    // across an `.await` (R29).
    let (out, db_id) = {
        let mut conn = state.store.lock();
        require_session(&conn, &auth, now)?;
        let writer = server_writer(&conn)?;
        let db_id = db_id(&conn)?;
        (
            records::apply_web_writes(&mut conn, &req.records, &writer, now)?,
            db_id,
        )
    };
    match out {
        WebWriteOutcome::Stored(records) => Ok(Json(WebWriteResponse { records, db_id })),
        WebWriteOutcome::Stale { index } => Err(ApiError::new(
            StatusCode::CONFLICT,
            "stale",
            "the record changed since it was read",
        )
        .with_index(index)),
        WebWriteOutcome::KindMismatch { index } => Err(ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "invalid_record",
            "kind_mismatch",
        )
        .with_index(index)),
        WebWriteOutcome::LoggedRecord { index } => Err(ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "invalid_record",
            "logged_record",
        )
        .with_index(index)),
    }
}
