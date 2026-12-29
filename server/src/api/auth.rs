//! The web session cookie, the bearer header and the auth extractors (R23, R24, R40): the adapter side of the
//! credentials the slices make.

use super::AppState;
use crate::api::error::ApiError;
use crate::slices::accounts::{SESSION_MS, WebSession};
use crate::slices::db::{Credential, Reader, StoreError};
use crate::slices::devices::DeviceAuth;
use axum::extract::FromRequestParts;
use axum::http::request::Parts;
use axum::http::{HeaderMap, header};

pub const SESSION_COOKIE: &str = "sibyl_session";

pub fn session_cookie(token: &str) -> String {
    format!(
        "{SESSION_COOKIE}={token}; HttpOnly; SameSite=Lax; Path=/; Max-Age={}",
        SESSION_MS / 1000
    )
}

pub fn cleared_cookie() -> String {
    format!("{SESSION_COOKIE}=; HttpOnly; SameSite=Lax; Path=/; Max-Age=0")
}

pub fn cookie_value(headers: &HeaderMap, name: &str) -> Option<String> {
    for h in headers.get_all(header::COOKIE) {
        let Ok(s) = h.to_str() else { continue };
        for part in s.split(';') {
            if let Some((k, v)) = part.trim().split_once('=')
                && k == name
            {
                return Some(v.to_string());
            }
        }
    }
    None
}

/// Exactly 64 lowercase hex characters (R40).
pub fn is_token(s: &str) -> bool {
    s.len() == 64
        && s.bytes()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
}

pub fn bearer(headers: &HeaderMap) -> Option<&str> {
    headers
        .get(header::AUTHORIZATION)?
        .to_str()
        .ok()?
        .strip_prefix("Bearer ")
}

/// Legacy until the pairing, pictures and Home Assistant handlers call their owners (plan 1 Tasks 7–9): the
/// credential still live, under the caller's store lock.
pub(crate) fn require_session(
    c: &rusqlite::Connection,
    who: &dyn Credential,
    now_ms: i64,
) -> Result<(), ApiError> {
    match who.is_live(&Reader::new(c), now_ms) {
        Ok(true) => Ok(()),
        Ok(false) => Err(ApiError::unauthorized()),
        Err(e) => Err(ApiError::from(e as StoreError)),
    }
}

pub enum AnyAuth {
    Account(WebSession),
    Device(DeviceAuth),
}

fn device_from(parts: &Parts, state: &AppState) -> Result<DeviceAuth, ApiError> {
    let token = bearer(&parts.headers).ok_or_else(ApiError::unauthorized)?;
    if !is_token(token) {
        return Err(ApiError::unauthorized());
    }
    state
        .devices
        .authenticate(token)?
        .ok_or_else(ApiError::unauthorized)
}

fn account_from(parts: &Parts, state: &AppState) -> Result<WebSession, ApiError> {
    let token = cookie_value(&parts.headers, SESSION_COOKIE).ok_or_else(ApiError::unauthorized)?;
    if !is_token(&token) {
        return Err(ApiError::unauthorized());
    }
    state
        .accounts
        .authenticate(&token)?
        .ok_or_else(ApiError::unauthorized)
}

impl FromRequestParts<AppState> for WebSession {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        account_from(parts, state)
    }
}

impl FromRequestParts<AppState> for DeviceAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        device_from(parts, state)
    }
}

impl FromRequestParts<AppState> for AnyAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        // A request that presents a bearer header is judged as a device, never falling back to a cookie.
        if parts.headers.contains_key(header::AUTHORIZATION) {
            device_from(parts, state).map(AnyAuth::Device)
        } else {
            account_from(parts, state).map(AnyAuth::Account)
        }
    }
}
