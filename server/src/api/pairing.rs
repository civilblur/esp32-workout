//! Pairing codes and device tokens (R23, R25, R26, R38): parse, call `slices::devices`, map its answer.

use super::AppState;
use super::extract::{JsonBody, PathParam};
use crate::api::error::ApiError;
use crate::slices::accounts::WebSession;
use crate::slices::devices::{DeviceAuth, DeviceError};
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

/// A devices owner's refusal as the API's reply.
fn device_error(e: DeviceError) -> ApiError {
    match e {
        DeviceError::BadName => ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_name",
            "name: 1-64 characters",
        ),
        DeviceError::BadCode => ApiError::new(
            StatusCode::UNAUTHORIZED,
            "bad_code",
            "wrong or expired pairing code",
        ),
        DeviceError::Unauthorized => ApiError::unauthorized(),
        DeviceError::Store(e) => e.into(),
    }
}

pub async fn issue_code(
    auth: WebSession,
    State(state): State<AppState>,
) -> Result<Response, ApiError> {
    let (code, expires_at_ms) = state
        .slices
        .devices
        .issue_code(&auth)
        .map_err(device_error)?;
    Ok((
        StatusCode::CREATED,
        Json(json!({"code": code, "expires_at_ms": expires_at_ms})),
    )
        .into_response())
}

pub async fn pair(
    State(state): State<AppState>,
    JsonBody(req): JsonBody<PairRequest>,
) -> Result<Response, ApiError> {
    let (token, id) = state
        .slices
        .devices
        .pair(&req.code, &req.name)
        .map_err(device_error)?;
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
    let name = state
        .slices
        .devices
        .name(auth.device_id())?
        .unwrap_or_default();
    Ok(Json(json!({"device_id": auth.device_id(), "name": name})))
}

pub async fn list(
    _auth: WebSession,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let rows = state.slices.devices.list()?;
    Ok(Json(json!({"devices": rows})))
}

pub async fn revoke(
    auth: WebSession,
    State(state): State<AppState>,
    PathParam(id): PathParam<i64>,
) -> Result<StatusCode, ApiError> {
    if state
        .slices
        .devices
        .revoke(&auth, id)
        .map_err(device_error)?
    {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::new(
            StatusCode::NOT_FOUND,
            "not_found",
            "no such device",
        ))
    }
}
