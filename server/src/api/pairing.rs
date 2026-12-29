//! Pairing codes and device tokens (R23, R25, R26, R38).

use super::AppState;
use super::extract::{JsonBody, PathParam};
use crate::api::auth::require_session;
use crate::api::error::ApiError;
use crate::auth::DeviceAuth;
use crate::ids::{random_hex, sha256_hex};
use crate::slices::accounts::{SessionHash, WebSession};
use crate::slices::db::{Credential, Reader};
use crate::slices::devices::store as devices;
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use serde_json::{Value, json};

#[derive(Deserialize)]
pub struct PairRequest {
    pub code: String,
    pub name: String,
}

pub async fn issue_code(
    auth: WebSession,
    State(state): State<AppState>,
) -> Result<Response, ApiError> {
    let now = state.clock.now_ms();
    // Under the store lock: a session that has ended cannot replace the active code. Lock order: store, pairing.
    let (code, expires_at_ms) = {
        let conn = state.store.lock();
        require_session(&conn, &auth, now)?;
        state.pairing.issue(auth.session_hash(), now)
    };
    Ok((
        StatusCode::CREATED,
        Json(json!({"code": code, "expires_at_ms": expires_at_ms})),
    )
        .into_response())
}

fn bad_code() -> ApiError {
    ApiError::new(
        StatusCode::UNAUTHORIZED,
        "bad_code",
        "wrong or expired pairing code",
    )
}

pub async fn pair(
    State(state): State<AppState>,
    JsonBody(req): JsonBody<PairRequest>,
) -> Result<Response, ApiError> {
    // The name is checked first, so a bad name does not count as a wrong code.
    if !(1..=64).contains(&req.name.chars().count()) {
        return Err(ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_name",
            "name: 1-64 characters",
        ));
    }
    let now = state.clock.now_ms();
    // Fail closed: a wrong code counts before anything else; the 5th voids the code (plan 2's ruling, kept by plan 4).
    let token = random_hex(32);
    // The session check and the new device share one lock: no logout, password change or removal in between.
    let id = {
        let conn = state.store.lock();
        let session = state.pairing.redeem(&req.code, now).ok_or_else(bad_code)?;
        if !SessionHash::new(session).is_live(&Reader::new(&conn), now)? {
            return Err(bad_code());
        }
        devices::create(&conn, &req.name, &sha256_hex(&token), now)?
    };
    Ok((
        StatusCode::CREATED,
        Json(json!({"token": token, "device_id": id})),
    )
        .into_response())
}

pub async fn device(
    auth: DeviceAuth,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let name = devices::name(&state.store.lock(), auth.device_id)?.unwrap_or_default();
    Ok(Json(json!({"device_id": auth.device_id, "name": name})))
}

pub async fn list(
    _auth: WebSession,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let rows = devices::list(&state.store.lock())?;
    Ok(Json(json!({"devices": rows})))
}

pub async fn revoke(
    _auth: WebSession,
    State(state): State<AppState>,
    PathParam(id): PathParam<i64>,
) -> Result<StatusCode, ApiError> {
    if devices::revoke(&state.store.lock(), id, state.clock.now_ms())? {
        state.streams.close_device(id);
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::new(
            StatusCode::NOT_FOUND,
            "not_found",
            "no such device",
        ))
    }
}
