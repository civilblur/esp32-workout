//! MCP tokens (spec "Access: the MCP token"): parse, call `slices::mcp_access`, map its answer. Web session only.

use super::AppState;
use super::extract::{JsonBody, PathParam};
use crate::api::error::ApiError;
use crate::slices::accounts::WebSession;
use crate::slices::mcp_access::{AccessError, MAX_TOKENS};
use axum::Json;
use axum::extract::State;
use axum::http::{StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use serde_json::{Value, json};

#[derive(Deserialize)]
pub struct NewTokenRequest {
    pub name: String,
}

/// The MCP token owner's refusal as the API's reply.
fn access_error(e: AccessError) -> ApiError {
    match e {
        AccessError::BadName => ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_name",
            "name: 1-64 characters, no control characters",
        ),
        AccessError::NameTaken => ApiError::new(
            StatusCode::CONFLICT,
            "name_taken",
            "a live MCP token has this name; choose another",
        ),
        AccessError::TooMany => ApiError::new(
            StatusCode::CONFLICT,
            "too_many_tokens",
            format!("at most {MAX_TOKENS} MCP tokens; remove one first"),
        ),
        AccessError::Unauthorized => ApiError::unauthorized(),
        AccessError::Store(e) => e.into(),
    }
}

pub async fn list(
    _auth: WebSession,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let tokens = state.slices.mcp_access.list()?;
    Ok(Json(json!({ "tokens": tokens })))
}

/// 201 with the token, shown this once: `Cache-Control: no-store`.
pub async fn create(
    auth: WebSession,
    State(state): State<AppState>,
    JsonBody(req): JsonBody<NewTokenRequest>,
) -> Result<Response, ApiError> {
    let made = state
        .slices
        .mcp_access
        .create(&auth, &req.name)
        .map_err(access_error)?;
    Ok((
        StatusCode::CREATED,
        [(header::CACHE_CONTROL, "no-store")],
        Json(json!({
            "id": made.id,
            "name": made.name,
            "token": made.token,
            "created_at_ms": made.created_at_ms,
        })),
    )
        .into_response())
}

pub async fn revoke(
    auth: WebSession,
    State(state): State<AppState>,
    PathParam(id): PathParam<i64>,
) -> Result<StatusCode, ApiError> {
    if state
        .slices
        .mcp_access
        .revoke(&auth, id)
        .map_err(access_error)?
    {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::new(
            StatusCode::NOT_FOUND,
            "not_found",
            "no such MCP token",
        ))
    }
}
