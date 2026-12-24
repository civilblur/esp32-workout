//! Setup, login, logout, me, accounts (R23–R25, R27, R39).

use super::AppState;
use super::extract::JsonBody;
use crate::auth::{
    AccountAuth, SESSION_COOKIE, SESSION_MS, cleared_cookie, cookie_value, dummy_hash,
    hash_password, session_cookie, verify_password,
};
use crate::error::ApiError;
use crate::ids::{random_hex, sha256_hex};
use crate::store::accounts;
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

fn unprocessable(code: &'static str, detail: &str) -> ApiError {
    ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, code, detail)
}

/// Lowercases the name, then checks name and password (R24); returns the lowercased name.
fn check_credentials(c: &Credentials) -> Result<String, ApiError> {
    let name = c.username.to_lowercase();
    let n = name.chars().count();
    if !(1..=32).contains(&n)
        || !name
            .chars()
            .all(|ch| ch.is_ascii_lowercase() || ch.is_ascii_digit() || "_.-".contains(ch))
    {
        return Err(unprocessable(
            "bad_username",
            "user name: 1-32 characters of a-z, 0-9, _, . or -",
        ));
    }
    if !(6..=128).contains(&c.password.chars().count()) {
        return Err(unprocessable("bad_password", "password: 6-128 characters"));
    }
    Ok(name)
}

fn with_cookie(status: StatusCode, cookie: String, body: Option<Value>) -> Response {
    let set: [(HeaderName, String); 1] = [(header::SET_COOKIE, cookie)];
    match body {
        Some(b) => (status, set, Json(b)).into_response(),
        None => (status, set).into_response(),
    }
}

/// Makes a session for the account and returns the new cookie.
fn open_session(state: &AppState, account_id: i64) -> Result<String, ApiError> {
    let token = random_hex(32);
    let expires = state.clock.now_ms() + SESSION_MS;
    accounts::create_session(
        &state.store.lock(),
        account_id,
        &sha256_hex(&token),
        expires,
    )?;
    Ok(session_cookie(&token))
}

pub async fn setup_status(State(state): State<AppState>) -> Result<Json<Value>, ApiError> {
    let n = accounts::count(&state.store.lock())?;
    Ok(Json(json!({"needs_setup": n == 0})))
}

fn already_set_up() -> ApiError {
    ApiError::new(
        StatusCode::CONFLICT,
        "already_set_up",
        "an account already exists",
    )
}

pub async fn setup(
    State(state): State<AppState>,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = check_credentials(&c)?;
    if accounts::count(&state.store.lock())? > 0 {
        return Err(already_set_up());
    }
    let phc = hash_password(&c.password);
    // The check and the insert share one lock: two racing first visits cannot both win.
    let id = {
        let conn = state.store.lock();
        if accounts::count(&conn)? > 0 {
            return Err(already_set_up());
        }
        accounts::create(&conn, &name, &phc, state.clock.now_ms())?.ok_or_else(already_set_up)?
    };
    let cookie = open_session(&state, id)?;
    Ok(with_cookie(
        StatusCode::CREATED,
        cookie,
        Some(json!({"username": name})),
    ))
}

fn bad_login() -> ApiError {
    ApiError::new(
        StatusCode::UNAUTHORIZED,
        "bad_login",
        "wrong user name or password",
    )
}

pub async fn login(
    State(state): State<AppState>,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = c.username.to_lowercase();
    let now = state.clock.now_ms();
    if state.login_limiter.blocked(&name, now) {
        return Err(ApiError::new(
            StatusCode::TOO_MANY_REQUESTS,
            "rate_limited",
            "too many failed logins, try again later",
        ));
    }
    let found = {
        let conn = state.store.lock();
        accounts::purge_expired_sessions(&conn, now)?;
        accounts::find(&conn, &name)?
    };
    // Hash outside the store lock; an unknown name verifies against a dummy so timing matches (R39).
    let (account, phc) = match found {
        Some((id, phc)) => (Some(id), phc),
        None => (None, dummy_hash().to_string()),
    };
    let ok = verify_password(&c.password, &phc);
    let Some(id) = account.filter(|_| ok) else {
        state.login_limiter.failed(&name, now);
        return Err(bad_login());
    };
    state.login_limiter.succeeded(&name);
    let cookie = open_session(&state, id)?;
    Ok(with_cookie(
        StatusCode::OK,
        cookie,
        Some(json!({"username": name})),
    ))
}

/// Always 204 with the expired cookie, even without a valid cookie.
pub async fn logout(
    State(state): State<AppState>,
    headers: HeaderMap,
) -> Result<Response, ApiError> {
    if let Some(token) = cookie_value(&headers, SESSION_COOKIE) {
        accounts::delete_session(&state.store.lock(), &sha256_hex(&token))?;
    }
    Ok(with_cookie(StatusCode::NO_CONTENT, cleared_cookie(), None))
}

pub async fn me(auth: AccountAuth) -> Json<Value> {
    Json(json!({"username": auth.username}))
}

pub async fn list(
    _auth: AccountAuth,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let names = accounts::list(&state.store.lock())?;
    Ok(Json(json!({"accounts": names})))
}

pub async fn create(
    _auth: AccountAuth,
    State(state): State<AppState>,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = check_credentials(&c)?;
    let phc = hash_password(&c.password);
    let made = accounts::create(&state.store.lock(), &name, &phc, state.clock.now_ms())?;
    if made.is_none() {
        return Err(ApiError::new(
            StatusCode::CONFLICT,
            "username_taken",
            "that user name is taken",
        ));
    }
    Ok((StatusCode::CREATED, Json(json!({"username": name}))).into_response())
}
