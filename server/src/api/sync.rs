//! Sync push, pull and the Home Assistant options (R10, R14, R36, R41–R43).

use super::AppState;
use super::extract::{JsonBody, QueryParams};
use crate::api::error::ApiError;
use crate::auth::{AnyAuth, DeviceAuth};
use crate::ids::is_id;
use crate::protocol::{
    ChangesResponse, Invalid, PULL_DEFAULT, PULL_MAX, PushRequest, PushResponse,
};
use crate::slices::records::store as records;
use crate::store::{self, ha_options};
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;
use serde::Deserialize;
use serde_json::{Value, json};

/// A body over 1 MiB on a batch route (`/sync`, `/records`).
pub(super) fn too_large(e: ApiError) -> ApiError {
    if e.code == "too_large" {
        ApiError::new(
            StatusCode::PAYLOAD_TOO_LARGE,
            "batch_too_large",
            "body is over 1 MiB",
        )
    } else {
        e
    }
}

/// A batch fault as `{"error":code}`, a record fault as `invalid_record` with the code and index.
pub(super) fn invalid(inv: Invalid) -> ApiError {
    let status = StatusCode::from_u16(inv.status).unwrap_or(StatusCode::UNPROCESSABLE_ENTITY);
    match inv.index {
        Some(i) => ApiError::new(status, "invalid_record", inv.code).with_index(i),
        None => ApiError::new(status, inv.code, inv.detail),
    }
}

pub async fn push(
    _auth: DeviceAuth,
    State(state): State<AppState>,
    body: Result<JsonBody<PushRequest>, ApiError>,
) -> Result<Json<PushResponse>, ApiError> {
    let JsonBody(req) = body.map_err(too_large)?;
    req.validate().map_err(invalid)?;
    let now = state.clock.now_ms();
    // The reply is built only after apply_batch has committed (R42).
    let (out, db_id) = {
        let mut conn = state.store.lock();
        if req.writer == store::server_writer(&conn)? {
            return Err(ApiError::new(
                StatusCode::UNPROCESSABLE_ENTITY,
                "bad_writer",
                "writer is reserved for the server",
            ));
        }
        let db_id = store::db_id(&conn)?;
        (records::apply_batch(&mut conn, &req, now)?, db_id)
    };
    Ok(Json(PushResponse {
        acked_seq: out.acked_seq,
        stored: out.stored,
        kept: out.kept,
        future: out.future,
        server_time_ms: now,
        db_id,
    }))
}

#[derive(Deserialize)]
pub struct ChangesQuery {
    since: Option<i64>,
    limit: Option<i64>,
    exclude_writer: Option<String>,
}

fn bad(code: &'static str, detail: &str) -> ApiError {
    ApiError::new(StatusCode::BAD_REQUEST, code, detail)
}

pub async fn changes(
    _auth: AnyAuth,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<ChangesQuery>,
) -> Result<Json<ChangesResponse>, ApiError> {
    let since = q.since.unwrap_or(0);
    if since < 0 {
        return Err(bad("bad_since", "since must be 0 or more"));
    }
    let limit = q.limit.unwrap_or(PULL_DEFAULT as i64);
    if !(1..=PULL_MAX as i64).contains(&limit) {
        return Err(bad("bad_limit", "limit must be 1-500"));
    }
    if let Some(w) = &q.exclude_writer
        && !is_id(w)
    {
        return Err(bad("bad_writer", "exclude_writer is not an id"));
    }
    let (page, db_id) = {
        let conn = state.store.lock();
        let db_id = store::db_id(&conn)?;
        let page =
            records::changes_since(&conn, since, limit as usize, q.exclude_writer.as_deref())?;
        (page, db_id)
    };
    Ok(Json(ChangesResponse {
        records: page.records,
        next: page.next,
        more: page.more,
        db_id,
    }))
}

pub async fn put_ha_options(
    _auth: DeviceAuth,
    State(state): State<AppState>,
    JsonBody(v): JsonBody<Value>,
) -> Result<StatusCode, ApiError> {
    if !v.is_object() {
        return Err(ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_options",
            "options must be a JSON object",
        ));
    }
    ha_options::put(&state.store.lock(), &v.to_string(), state.clock.now_ms())?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn get_ha_options(
    _auth: AnyAuth,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let row = ha_options::get(&state.store.lock())?;
    Ok(Json(match row {
        Some((body, at)) => {
            let Ok(options) = serde_json::from_str::<Value>(&body) else {
                // Never the body: it names the home's devices.
                eprintln!("ha-options body does not parse");
                return Err(ApiError::internal());
            };
            json!({"options": options, "updated_at_ms": at})
        }
        None => json!({"options": null, "updated_at_ms": null}),
    }))
}
