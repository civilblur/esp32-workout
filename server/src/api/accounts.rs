//! Setup, login, logout, me, accounts, password change and removal (R23–R25, R27, R39, W19): parse, call
//! `slices::accounts`, map its answer. The cookies are built here from what the owner opened.

use super::AppState;
use super::auth::{SESSION_COOKIE, cleared_cookie, cookie_value, session_cookie};
use super::extract::{JsonBody, PathParam};
use crate::api::error::ApiError;
use crate::slices::accounts::{AccountError, Opened, WebSession};
use axum::Json;
use axum::extract::State;
use axum::http::{HeaderMap, HeaderName, StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use serde_json::{Value, json};

#[derive(Deserialize)]
pub struct Credentials {
    pub username: String,
    pub password: String,
}

/// An accounts owner's refusal as the API's reply.
pub(super) fn account_error(e: AccountError) -> ApiError {
    let (status, code, detail) = match e {
        AccountError::AlreadySetUp => (
            StatusCode::CONFLICT,
            "already_set_up",
            "an account already exists",
        ),
        AccountError::BadSetupToken => (
            StatusCode::UNAUTHORIZED,
            "bad_setup_token",
            "the setup token is missing or wrong (see the server's start-up log)",
        ),
        AccountError::BadUsername => (
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_username",
            "user name: 1-32 characters of a-z, 0-9, _, . or -, not only dots",
        ),
        AccountError::BadPassword => (
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_password",
            "password: 6-128 characters",
        ),
        AccountError::RateLimited => (
            StatusCode::TOO_MANY_REQUESTS,
            "rate_limited",
            "too many failed logins, try again later",
        ),
        AccountError::BadLogin => (
            StatusCode::UNAUTHORIZED,
            "bad_login",
            "wrong user name or password",
        ),
        AccountError::UsernameTaken => (
            StatusCode::CONFLICT,
            "username_taken",
            "that user name is taken",
        ),
        AccountError::CannotRemoveSelf => (
            StatusCode::CONFLICT,
            "cannot_remove_self",
            "you cannot remove your own account",
        ),
        AccountError::NotFound => (StatusCode::NOT_FOUND, "not_found", "no such account"),
        AccountError::Unauthorized => return ApiError::unauthorized(),
        AccountError::Busy => (
            StatusCode::SERVICE_UNAVAILABLE,
            "busy",
            "the server is busy, try again",
        ),
        AccountError::Internal => return ApiError::internal(),
    };
    ApiError::new(status, code, detail)
}

fn with_cookie(status: StatusCode, cookie: String, body: Option<Value>) -> Response {
    let set: [(HeaderName, String); 1] = [(header::SET_COOKIE, cookie)];
    match body {
        Some(b) => (status, set, Json(b)).into_response(),
        None => (status, set).into_response(),
    }
}

/// What `/setup`, `/login` and `/me` answer: who, and when the session ends, after which the web app no longer shows
/// its offline copy.
fn session_reply(username: &str, expires_at_ms: i64) -> Value {
    json!({"username": username, "expires_at_ms": expires_at_ms})
}

/// The new session's cookie and reply.
fn opened(status: StatusCode, o: Opened) -> Response {
    with_cookie(
        status,
        session_cookie(&o.token),
        Some(session_reply(&o.username, o.expires_at_ms)),
    )
}

pub async fn setup_status(State(state): State<AppState>) -> Result<Json<Value>, ApiError> {
    let needs_setup = state.slices.accounts.needs_setup()?;
    Ok(Json(json!({"needs_setup": needs_setup})))
}

#[derive(Deserialize)]
pub struct SetupBody {
    pub username: String,
    pub password: String,
    #[serde(default)]
    pub setup_token: Option<String>,
}

pub async fn setup(
    State(state): State<AppState>,
    headers: HeaderMap,
    JsonBody(b): JsonBody<SetupBody>,
) -> Result<Response, ApiError> {
    let old = cookie_value(&headers, SESSION_COOKIE);
    let o = state
        .slices
        .accounts
        .setup(b.username, b.password, b.setup_token, old.as_deref())
        .await
        .map_err(account_error)?;
    Ok(opened(StatusCode::CREATED, o))
}

pub async fn login(
    State(state): State<AppState>,
    headers: HeaderMap,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let old = cookie_value(&headers, SESSION_COOKIE);
    let o = state
        .slices
        .accounts
        .login(c.username, c.password, old.as_deref())
        .await
        .map_err(account_error)?;
    Ok(opened(StatusCode::OK, o))
}

/// Always 204 with the expired cookie, even without a valid cookie.
pub async fn logout(
    State(state): State<AppState>,
    headers: HeaderMap,
) -> Result<Response, ApiError> {
    if let Some(token) = cookie_value(&headers, SESSION_COOKIE) {
        state.slices.accounts.logout(&token)?;
    }
    Ok(with_cookie(StatusCode::NO_CONTENT, cleared_cookie(), None))
}

pub async fn me(auth: WebSession) -> Json<Value> {
    Json(session_reply(auth.username(), auth.expires_at_ms()))
}

pub async fn list(
    _auth: WebSession,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let names = state.slices.accounts.list()?;
    Ok(Json(json!({"accounts": names})))
}

pub async fn create(
    auth: WebSession,
    State(state): State<AppState>,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = state
        .slices
        .accounts
        .create(&auth, c.username, c.password)
        .await
        .map_err(account_error)?;
    Ok((StatusCode::CREATED, Json(json!({"username": name}))).into_response())
}

#[derive(Deserialize)]
pub struct PasswordChange {
    pub current_password: String,
    pub new_password: String,
}

/// W19: the current password goes through the login limiter; success ends the account's other sessions.
pub async fn change_password(
    auth: WebSession,
    State(state): State<AppState>,
    JsonBody(b): JsonBody<PasswordChange>,
) -> Result<StatusCode, ApiError> {
    state
        .slices
        .accounts
        .change_password(&auth, b.current_password, b.new_password)
        .await
        .map_err(account_error)?;
    Ok(StatusCode::NO_CONTENT)
}

/// W19: its sessions end with it, and with them the pairing codes they issued (W42).
pub async fn remove(
    auth: WebSession,
    State(state): State<AppState>,
    PathParam(username): PathParam<String>,
) -> Result<StatusCode, ApiError> {
    state
        .slices
        .accounts
        .remove(&auth, &username)
        .map_err(account_error)?;
    Ok(StatusCode::NO_CONTENT)
}
