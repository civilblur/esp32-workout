//! Pairing codes and device tokens (R23, R25, R26, R38).

use super::AppState;
use super::extract::{JsonBody, PathParam};
use crate::auth::{AccountAuth, DeviceAuth};
use crate::error::ApiError;
use crate::ids::{random_hex, sha256_hex};
use crate::store::devices;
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

pub async fn issue_code(_auth: AccountAuth, State(state): State<AppState>) -> Response {
    let (code, expires_at_ms) = state.pairing.issue(state.clock.now_ms());
    (
        StatusCode::CREATED,
        Json(json!({"code": code, "expires_at_ms": expires_at_ms})),
    )
        .into_response()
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
    if !state.pairing.redeem(&req.code, now) {
        return Err(ApiError::new(
            StatusCode::UNAUTHORIZED,
            "bad_code",
            "wrong or expired pairing code",
        ));
    }
    let token = random_hex(32);
    let id = devices::create(&state.store.lock(), &req.name, &sha256_hex(&token), now)?;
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
    _auth: AccountAuth,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let rows = devices::list(&state.store.lock())?;
    Ok(Json(json!({"devices": rows})))
}

pub async fn revoke(
    _auth: AccountAuth,
    State(state): State<AppState>,
    PathParam(id): PathParam<i64>,
) -> Result<StatusCode, ApiError> {
    if devices::revoke(&state.store.lock(), id, state.clock.now_ms())? {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::new(
            StatusCode::NOT_FOUND,
            "not_found",
            "no such device",
        ))
    }
}
