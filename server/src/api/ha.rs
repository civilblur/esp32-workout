//! The web app's Home Assistant login (plan 6e): `GET /api/v1/ha`, `POST /api/v1/ha/login`,
//! `POST /api/v1/ha/login/code`, `DELETE /api/v1/ha/session`. Web session only: a device token gets 401.

use super::AppState;
use super::extract::JsonBody;
use crate::auth::AccountAuth;
use crate::error::ApiError;
use crate::ha::WebSession;
use crate::ha::login::HaError;
use crate::ha::secret::Secret;
use axum::Json;
use axum::extract::State;
use axum::http::StatusCode;
use serde::Deserialize;
use serde_json::{Value, json};

#[derive(Deserialize)]
pub struct LoginBody {
    pub url: String,
    pub username: String,
    pub password: Secret,
}

#[derive(Deserialize)]
pub struct CodeBody {
    pub code: Secret,
}

impl From<HaError> for ApiError {
    fn from(e: HaError) -> Self {
        ApiError::new(e.status(), e.code(), e.detail())
    }
}

/// The request's web session, checked again after Home Assistant answers.
fn web<'a>(state: &'a AppState, auth: &'a AccountAuth) -> WebSession<'a> {
    WebSession {
        store: &state.store,
        hash: &auth.session_hash,
    }
}

pub async fn status(_auth: AccountAuth, State(state): State<AppState>) -> Json<Value> {
    Json(state.ha.status())
}

pub async fn login(
    auth: AccountAuth,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<LoginBody>,
) -> Result<Json<Value>, ApiError> {
    let result = state
        .ha
        .web_login(
            &web(&state, &auth),
            &body.url,
            &body.username,
            &body.password,
            &*state.clock,
        )
        .await?;
    Ok(Json(json!({"result": result.as_str()})))
}

pub async fn code(
    auth: AccountAuth,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<CodeBody>,
) -> Result<Json<Value>, ApiError> {
    let result = state
        .ha
        .web_code(&web(&state, &auth), &body.code, &*state.clock)
        .await?;
    Ok(Json(json!({"result": result.as_str()})))
}

pub async fn logout(
    auth: AccountAuth,
    State(state): State<AppState>,
) -> Result<StatusCode, ApiError> {
    state.ha.logout(&web(&state, &auth), &*state.clock).await?;
    Ok(StatusCode::NO_CONTENT)
}
