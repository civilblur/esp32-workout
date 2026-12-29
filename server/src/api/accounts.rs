//! Setup, login, logout, me, accounts, password change and removal (R23–R25, R27, R39, W19).
//!
//! Argon2 runs off the async worker, so an account can be removed, or its password changed, while a request is
//! waiting for a hash. Every write after such a wait checks again under the same lock.

use super::AppState;
use super::extract::{JsonBody, PathParam};
use crate::api::error::ApiError;
use crate::auth::{
    AccountAuth, SESSION_COOKIE, SESSION_MS, cleared_cookie, constant_time_eq, cookie_value,
    dummy_hash, hash_password_blocking, require_session, session_cookie, verify_password_blocking,
};
use crate::ids::{random_hex, sha256_hex};
use crate::slices::accounts::store as accounts;
use crate::slices::db::StoreError;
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
    if !name_is_possible(&name) {
        return Err(unprocessable(
            "bad_username",
            "user name: 1-32 characters of a-z, 0-9, _, . or -, not only dots",
        ));
    }
    check_password(&c.password)?;
    Ok(name)
}

fn check_password(password: &str) -> Result<(), ApiError> {
    if !(6..=128).contains(&password.chars().count()) {
        return Err(unprocessable("bad_password", "password: 6-128 characters"));
    }
    Ok(())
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

/// Makes a session for the account in place of the one the request's cookie names, and returns the new cookie and its
/// expiry; `None` when the account no longer has the password hash `phc` (removed, or the password changed). The salt
/// is random, so another account under a reused id never matches.
fn open_session(
    state: &AppState,
    headers: &HeaderMap,
    account_id: i64,
    phc: &str,
) -> Result<Option<(String, i64)>, ApiError> {
    let token = random_hex(32);
    let expires = state.clock.now_ms() + SESSION_MS;
    let conn = state.store.lock();
    if accounts::password_hash(&conn, account_id)?.as_deref() != Some(phc) {
        return Ok(None);
    }
    accounts::create_session(&conn, account_id, &sha256_hex(&token), expires)?;
    // The browser drops the old cookie for the new one, so nothing could log that session out.
    if let Some(old) = cookie_value(headers, SESSION_COOKIE) {
        let old = sha256_hex(&old);
        accounts::delete_session(&conn, &old)?;
        state.streams.close_session(&old);
    }
    Ok(Some((session_cookie(&token), expires)))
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
    // Order: already set up (409), then the setup token (401), then the credentials (422).
    if accounts::count(&state.store.lock())? > 0 {
        return Err(already_set_up());
    }
    let given = b.setup_token.unwrap_or_default();
    let token_ok = {
        let t = state.setup_token.lock().unwrap_or_else(|e| e.into_inner());
        t.as_deref()
            .is_some_and(|want| constant_time_eq(want, &given))
    };
    if !token_ok {
        return Err(ApiError::new(
            StatusCode::UNAUTHORIZED,
            "bad_setup_token",
            "the setup token is missing or wrong (see the server's start-up log)",
        ));
    }
    let c = Credentials {
        username: b.username,
        password: b.password,
    };
    let name = check_credentials(&c)?;
    let phc = hash_password_blocking(c.password).await?;
    // The check and the insert share one lock: two racing first visits cannot both win.
    let id = {
        let conn = state.store.lock();
        if accounts::count(&conn)? > 0 {
            return Err(already_set_up());
        }
        accounts::create(&conn, &name, &phc, state.clock.now_ms())?.ok_or_else(already_set_up)?
    };
    *state.setup_token.lock().unwrap_or_else(|e| e.into_inner()) = None;
    let (cookie, expires) =
        open_session(&state, &headers, id, &phc)?.ok_or_else(ApiError::internal)?;
    Ok(with_cookie(
        StatusCode::CREATED,
        cookie,
        Some(session_reply(&name, expires)),
    ))
}

fn rate_limited() -> ApiError {
    ApiError::new(
        StatusCode::TOO_MANY_REQUESTS,
        "rate_limited",
        "too many failed logins, try again later",
    )
}

fn bad_login() -> ApiError {
    ApiError::new(
        StatusCode::UNAUTHORIZED,
        "bad_login",
        "wrong user name or password",
    )
}

/// R24's user-name shape; a name that fails it cannot exist. Not dots only: a browser folds `.` and `..` out of
/// `/accounts/{name}`, so such an account could not be removed (W43).
fn name_is_possible(name: &str) -> bool {
    (1..=32).contains(&name.chars().count())
        && name
            .chars()
            .all(|ch| ch.is_ascii_lowercase() || ch.is_ascii_digit() || "_.-".contains(ch))
        && name.chars().any(|ch| ch != '.')
}

pub async fn login(
    State(state): State<AppState>,
    headers: HeaderMap,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = c.username.to_lowercase();
    if !name_is_possible(&name) {
        // Same time and answer as a wrong password; nothing reaches the limiter.
        verify_password_blocking(c.password, dummy_hash().to_string()).await?;
        return Err(bad_login());
    }
    let now = state.clock.now_ms();
    let found = {
        let conn = state.store.lock();
        for session in accounts::purge_expired_sessions(&conn, now)? {
            state.streams.close_session(&session);
        }
        accounts::find(&conn, &name)
    }?;
    // The attempt is recorded before the password is checked: concurrent guesses cannot exceed the limit.
    if !state.login_limiter.try_begin(&name, found.is_some(), now) {
        return Err(rate_limited());
    }
    // Hash outside the store lock; an unknown name verifies against a dummy so timing matches (R39).
    let (account, phc) = match found {
        Some((id, phc)) => (Some(id), phc),
        None => (None, dummy_hash().to_string()),
    };
    let ok = match verify_password_blocking(c.password, phc.clone()).await {
        Ok(ok) => ok,
        Err(e) => {
            state.login_limiter.release(&name, now);
            return Err(e);
        }
    };
    let Some(id) = account.filter(|_| ok) else {
        return Err(bad_login());
    };
    let (cookie, expires) = match open_session(&state, &headers, id, &phc) {
        Ok(Some(c)) => c,
        Ok(None) => return Err(bad_login()),
        Err(e) => {
            state.login_limiter.release(&name, now);
            return Err(e);
        }
    };
    state.login_limiter.succeeded(&name);
    Ok(with_cookie(
        StatusCode::OK,
        cookie,
        Some(session_reply(&name, expires)),
    ))
}

/// Always 204 with the expired cookie, even without a valid cookie.
pub async fn logout(
    State(state): State<AppState>,
    headers: HeaderMap,
) -> Result<Response, ApiError> {
    if let Some(token) = cookie_value(&headers, SESSION_COOKIE) {
        let hash = sha256_hex(&token);
        accounts::delete_session(&state.store.lock(), &hash)?;
        state.streams.close_session(&hash);
    }
    Ok(with_cookie(StatusCode::NO_CONTENT, cleared_cookie(), None))
}

pub async fn me(auth: AccountAuth) -> Json<Value> {
    Json(session_reply(&auth.username, auth.expires_at_ms))
}

pub async fn list(
    _auth: AccountAuth,
    State(state): State<AppState>,
) -> Result<Json<Value>, ApiError> {
    let names = accounts::list(&state.store.lock())?;
    Ok(Json(json!({"accounts": names})))
}

pub async fn create(
    auth: AccountAuth,
    State(state): State<AppState>,
    JsonBody(c): JsonBody<Credentials>,
) -> Result<Response, ApiError> {
    let name = check_credentials(&c)?;
    let phc = hash_password_blocking(c.password).await?;
    let made = {
        let conn = state.store.lock();
        require_session(&conn, &auth, state.clock.now_ms())?;
        accounts::create(&conn, &name, &phc, state.clock.now_ms())?
    };
    if made.is_none() {
        return Err(ApiError::new(
            StatusCode::CONFLICT,
            "username_taken",
            "that user name is taken",
        ));
    }
    Ok((StatusCode::CREATED, Json(json!({"username": name}))).into_response())
}

#[derive(Deserialize)]
pub struct PasswordChange {
    pub current_password: String,
    pub new_password: String,
}

/// W19: the current password goes through the login limiter; success ends the account's other sessions.
pub async fn change_password(
    auth: AccountAuth,
    State(state): State<AppState>,
    JsonBody(b): JsonBody<PasswordChange>,
) -> Result<StatusCode, ApiError> {
    let now = state.clock.now_ms();
    if !state.login_limiter.try_begin(&auth.username, true, now) {
        return Err(rate_limited());
    }
    let result = replace_password(&state, &auth, b).await;
    match &result {
        Ok(()) => state.login_limiter.succeeded(&auth.username),
        // Only a wrong current password counts as a guess.
        Err(e) if e.code == "bad_login" => {}
        Err(_) => state.login_limiter.release(&auth.username, now),
    }
    result.map(|()| StatusCode::NO_CONTENT)
}

async fn replace_password(
    state: &AppState,
    auth: &AccountAuth,
    b: PasswordChange,
) -> Result<(), ApiError> {
    let old = accounts::password_hash(&state.store.lock(), auth.account_id)?
        .ok_or_else(ApiError::unauthorized)?;
    if !verify_password_blocking(b.current_password, old.clone()).await? {
        return Err(bad_login());
    }
    check_password(&b.new_password)?;
    let new = hash_password_blocking(b.new_password).await?;
    let mut conn = state.store.lock();
    let tx = conn.transaction().map_err(StoreError::from)?;
    // Removed, logged out or changed from another session while the hashes ran: nothing is written.
    require_session(&tx, auth, state.clock.now_ms())?;
    if accounts::password_hash(&tx, auth.account_id)?.as_deref() != Some(old.as_str()) {
        return Err(bad_login());
    }
    accounts::set_password(&tx, auth.account_id, &new)?;
    let ended = accounts::delete_other_sessions(&tx, auth.account_id, &auth.session_hash)?;
    tx.commit().map_err(StoreError::from)?;
    for session in ended {
        state.streams.close_session(&session);
    }
    Ok(())
}

/// W19: its sessions end with it, and with them the pairing codes they issued (W42). Paired devices belong to the
/// server and stay.
pub async fn remove(
    auth: AccountAuth,
    State(state): State<AppState>,
    PathParam(username): PathParam<String>,
) -> Result<StatusCode, ApiError> {
    let name = username.to_lowercase();
    let conn = state.store.lock();
    // Under the lock: of two accounts removing each other, only one can win, so one always remains.
    require_session(&conn, &auth, state.clock.now_ms())?;
    if name == auth.username {
        return Err(ApiError::new(
            StatusCode::CONFLICT,
            "cannot_remove_self",
            "you cannot remove your own account",
        ));
    }
    let ended = accounts::session_hashes(&conn, &name)?;
    if !accounts::remove(&conn, &name)? {
        return Err(ApiError::new(
            StatusCode::NOT_FOUND,
            "not_found",
            "no such account",
        ));
    }
    for session in ended {
        state.streams.close_session(&session);
    }
    Ok(StatusCode::NO_CONTENT)
}
