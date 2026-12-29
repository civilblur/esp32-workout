//! Home Assistant's login flow (`/auth/login_flow`), the two-factor code and the code exchange (`/auth/token`), by
//! the rules of NERV OS's `home_assistant/model/login_flow` and `HaService` (ported, not copied), plus revocation.

use crate::slices::home_assistant::address::{AddressPolicy, CheckedResolver, is_not_allowed};
use crate::slices::home_assistant::log;
use crate::slices::home_assistant::rest::{Capped, read_capped};
use crate::slices::home_assistant::secret::Secret;
use crate::slices::home_assistant::session_file::{HaSessionFile, MadeBy};
use crate::slices::home_assistant::url::{HaUrlError, normalize_ha_url_for};
use axum::http::StatusCode;
use reqwest::Client;
use serde_json::{Value, json};
use std::sync::Arc;
use std::time::Duration;

/// This server's identity in Home Assistant (listed under the user's refresh tokens, where the owner can revoke it).
pub const CLIENT_ID: &str = "http://sibyl-workoutd.local/";
/// Same shape as the device's (`http://sibyl-system-os.local/auth_callback`); nothing is ever sent there.
pub const REDIRECT_URI: &str = "http://sibyl-workoutd.local/auth_callback";
/// Every Home Assistant request, connect and reply included.
pub const REQUEST_TIMEOUT: Duration = Duration::from_secs(10);
/// A token reply is a few hundred bytes; one bigger than this is not Home Assistant's.
pub const MAX_TOKEN_REPLY_BYTES: usize = 64 << 10;

/// A token or login flow reply's JSON, read up to `MAX_TOKEN_REPLY_BYTES`. `Err(())` when it is bigger; `Ok(None)`
/// when it isn't JSON or couldn't be read.
async fn token_reply(reply: reqwest::Response) -> Result<Option<Value>, ()> {
    match read_capped(reply, MAX_TOKEN_REPLY_BYTES).await {
        Ok(bytes) => Ok(serde_json::from_slice(&bytes).ok()),
        Err(Capped::TooLarge) => {
            log::line("login reply too large");
            Err(())
        }
        Err(Capped::Failed(_)) => Ok(None),
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LoginResult {
    LoggedIn,
    TwoFactor,
}

impl LoginResult {
    pub fn as_str(self) -> &'static str {
        match self {
            LoginResult::LoggedIn => "logged_in",
            LoginResult::TwoFactor => "two_factor",
        }
    }
}

/// The errors of the Home Assistant routes (spec 6e "Web API", protocol/README.md). `HaRefused` carries Home
/// Assistant's reason (an abort reason, an unknown form error or step, or an HTTP status), never a token.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum HaError {
    BadUrl,
    /// The address is, or resolves to, one Home Assistant can't be at (`address.rs`): `bad_url` with its own detail.
    AddressNotAllowed,
    WrongLogin,
    UserNotAllowed,
    HaUnreachable,
    TlsUntrusted,
    HaRefused(String),
    LoginRunning,
    WrongCode,
    LoginExpired,
    /// LOG OUT while the login in use is the env login (from the server's settings): only a web login can be logged
    /// out of.
    EnvLogin,
    /// Logged in, but the session file couldn't be written ("Login not saved. Try again").
    SaveFailed,
    /// Logged out at Home Assistant, but the session file couldn't be erased.
    EraseFailed,
    /// The web session ended while Home Assistant answered; nothing was saved (`unauthorized`, as any route).
    SessionEnded,
}

impl HaError {
    pub fn code(&self) -> &'static str {
        match self {
            HaError::BadUrl | HaError::AddressNotAllowed => "bad_url",
            HaError::WrongLogin => "wrong_login",
            HaError::UserNotAllowed => "user_not_allowed",
            HaError::HaUnreachable => "ha_unreachable",
            HaError::TlsUntrusted => "tls_untrusted",
            HaError::HaRefused(_) => "ha_refused",
            HaError::LoginRunning => "login_running",
            HaError::WrongCode => "wrong_code",
            HaError::LoginExpired => "login_expired",
            HaError::EnvLogin => "env_login",
            HaError::SaveFailed => "save_failed",
            HaError::EraseFailed => "erase_failed",
            HaError::SessionEnded => "unauthorized",
        }
    }

    pub fn status(&self) -> StatusCode {
        match self {
            HaError::BadUrl | HaError::AddressNotAllowed => StatusCode::UNPROCESSABLE_ENTITY,
            HaError::WrongLogin | HaError::WrongCode | HaError::SessionEnded => {
                StatusCode::UNAUTHORIZED
            }
            HaError::UserNotAllowed => StatusCode::FORBIDDEN,
            HaError::HaUnreachable => StatusCode::SERVICE_UNAVAILABLE,
            HaError::TlsUntrusted | HaError::HaRefused(_) => StatusCode::BAD_GATEWAY,
            HaError::LoginRunning | HaError::EnvLogin => StatusCode::CONFLICT,
            HaError::LoginExpired => StatusCode::GONE,
            HaError::SaveFailed | HaError::EraseFailed => StatusCode::INTERNAL_SERVER_ERROR,
        }
    }

    pub fn detail(&self) -> String {
        match self {
            HaError::BadUrl => "not an http or https address of Home Assistant".into(),
            HaError::AddressNotAllowed => {
                "this address isn't allowed (loopback, link-local, unspecified, multicast or broadcast)".into()
            }
            HaError::WrongLogin => "wrong user name or password".into(),
            HaError::UserNotAllowed => "this user isn't allowed to log in".into(),
            HaError::HaUnreachable => "can't reach Home Assistant; try its IP address".into(),
            HaError::TlsUntrusted => "Home Assistant's certificate isn't trusted".into(),
            HaError::HaRefused(reason) => reason.clone(),
            HaError::LoginRunning => "another login is waiting for its code".into(),
            HaError::WrongCode => "wrong code; try again".into(),
            HaError::LoginExpired => "no login is waiting for a code; log in again".into(),
            HaError::EnvLogin => {
                "the login comes from the server's settings; only a web login can be logged out of".into()
            }
            HaError::SaveFailed => "logged in, but the login couldn't be saved; try again".into(),
            HaError::EraseFailed => "logged out, but the saved login couldn't be erased".into(),
            HaError::SessionEnded => "authentication required".into(),
        }
    }
}

impl From<HaUrlError> for HaError {
    fn from(e: HaUrlError) -> HaError {
        match e {
            HaUrlError::NotHttp => HaError::BadUrl,
            HaUrlError::NotAllowed => HaError::AddressNotAllowed,
        }
    }
}

/// One HTTP client for every Home Assistant request: 10 s timeout, rustls, no redirects (a token or a password never
/// follows one to another host), names resolved through `CheckedResolver` (a name that resolves to a refused address
/// is refused, and the connection goes to a checked one), and no proxy (a proxy would resolve the name itself).
pub fn http_client(addresses: AddressPolicy) -> Client {
    Client::builder()
        .timeout(REQUEST_TIMEOUT)
        .redirect(reqwest::redirect::Policy::none())
        .no_proxy()
        .dns_resolver(Arc::new(CheckedResolver::new(addresses)))
        .build()
        .expect("the Home Assistant HTTP client builds")
}

/// What a login gave: a session, or a flow waiting for its code.
pub enum Begun {
    LoggedIn(HaSessionFile),
    TwoFactor { url: String, flow_id: String },
}

/// One answer of `/auth/login_flow`.
enum Step {
    Form {
        flow_id: String,
        step_id: String,
        error: Option<String>,
    },
    Done {
        auth_code: Secret,
    },
    Aborted {
        reason: String,
    },
}

/// Starts a flow and sends the credentials; on `create_entry` trades the code for tokens.
pub async fn begin(
    client: &Client,
    addresses: AddressPolicy,
    typed_url: &str,
    username: &str,
    password: &Secret,
    now_ms: i64,
) -> Result<Begun, HaError> {
    let url = normalize_ha_url_for(typed_url, addresses)?;
    let start = json!({"client_id": CLIENT_ID, "handler": ["homeassistant", null],
        "redirect_uri": REDIRECT_URI});
    let flow_id = match post_step(client, &format!("{url}/auth/login_flow"), &start).await? {
        Step::Form {
            flow_id,
            step_id,
            error: None,
        } if step_id == "init" => flow_id,
        other => return Err(refusal(other)),
    };
    let credentials =
        json!({"client_id": CLIENT_ID, "username": username, "password": password.expose()});
    let step = post_step(
        client,
        &format!("{url}/auth/login_flow/{flow_id}"),
        &credentials,
    )
    .await?;
    match step {
        Step::Done { auth_code } => exchange(client, &url, username, &auth_code, now_ms)
            .await
            .map(Begun::LoggedIn),
        Step::Form {
            flow_id,
            step_id,
            error: None,
        } if step_id == "mfa" => Ok(Begun::TwoFactor { url, flow_id }),
        other => Err(refusal(other)),
    }
}

/// Sends the two-factor code on a waiting flow. `WrongCode` leaves the flow open for another try.
pub async fn send_code(
    client: &Client,
    url: &str,
    username: &str,
    flow_id: &str,
    code: &Secret,
    now_ms: i64,
) -> Result<HaSessionFile, HaError> {
    let body = json!({"client_id": CLIENT_ID, "code": code.expose()});
    match post_step(client, &format!("{url}/auth/login_flow/{flow_id}"), &body).await {
        // Home Assistant forgot the flow (restarted, or its own timeout).
        Err(HaError::HaRefused(r)) if r == "HTTP 404" => Err(HaError::LoginExpired),
        Err(e) => Err(e),
        Ok(Step::Done { auth_code }) => exchange(client, url, username, &auth_code, now_ms).await,
        Ok(Step::Form {
            error: Some(e),
            step_id,
            ..
        }) if e == "invalid_code" && step_id == "mfa" => Err(HaError::WrongCode),
        Ok(other) => Err(refusal(other)),
    }
}

/// Revokes a refresh token (`POST /auth/revoke`). Home Assistant answers 200 whether or not it knew the token.
pub async fn revoke(client: &Client, url: &str, refresh_token: &Secret) -> Result<(), HaError> {
    let reply = client
        .post(format!("{url}/auth/revoke"))
        .form(&[("token", refresh_token.expose())])
        .send()
        .await
        .map_err(send_error)?;
    match reply.status() {
        s if s.is_success() => Ok(()),
        s => Err(status_error(s)),
    }
}

/// Why a refresh gave no new access token.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum RefreshError {
    /// `invalid_grant` or `access_denied` (as JSON on a 400, 401 or 403): the session is over.
    Revoked,
    /// Anything else, a proxy's HTML 403 included: the session is kept. The reason holds no body.
    Failed(String),
    /// Home Assistant's name resolves to an address it can't be at: nothing was sent.
    NotAllowed,
}

/// Trades the refresh token for a new access token (`grant_type=refresh_token`): the token and its expiry
/// (`now_ms` + `expires_in`). The revocation rule is NERV OS's `is_session_revoked`.
pub async fn refresh(
    client: &Client,
    url: &str,
    refresh_token: &Secret,
    now_ms: i64,
) -> Result<(Secret, i64), RefreshError> {
    let reply = client
        .post(format!("{url}/auth/token"))
        .form(&[
            ("grant_type", "refresh_token"),
            ("refresh_token", refresh_token.expose()),
            ("client_id", CLIENT_ID),
        ])
        .send()
        .await
        .map_err(|e| match send_error(e) {
            HaError::AddressNotAllowed => RefreshError::NotAllowed,
            e => RefreshError::Failed(e.code().into()),
        })?;
    let status = reply.status();
    let body = token_reply(reply)
        .await
        .map_err(|()| RefreshError::Failed("reply too large".into()))?;
    let error = body.as_ref().and_then(|b| b["error"].as_str());
    if matches!(status.as_u16(), 400 | 401 | 403)
        && matches!(error, Some("invalid_grant" | "access_denied"))
    {
        return Err(RefreshError::Revoked);
    }
    if !status.is_success() {
        return Err(RefreshError::Failed(format!("HTTP {}", status.as_u16())));
    }
    let not_ha = || RefreshError::Failed("not a Home Assistant reply".into());
    let body = body.ok_or_else(not_ha)?;
    let access = body["access_token"]
        .as_str()
        .filter(|s| !s.is_empty())
        .ok_or_else(not_ha)?;
    let expires_in = body["expires_in"].as_i64().ok_or_else(not_ha)?;
    Ok((
        Secret::from(access),
        now_ms.saturating_add(expires_in.saturating_mul(1000)),
    ))
}

async fn exchange(
    client: &Client,
    url: &str,
    username: &str,
    auth_code: &Secret,
    now_ms: i64,
) -> Result<HaSessionFile, HaError> {
    let reply = client
        .post(format!("{url}/auth/token"))
        .form(&[
            ("grant_type", "authorization_code"),
            ("code", auth_code.expose()),
            ("client_id", CLIENT_ID),
        ])
        .send()
        .await
        .map_err(send_error)?;
    let status = reply.status();
    let body = token_reply(reply).await.map_err(|()| not_ha())?;
    if !status.is_success() {
        // Home Assistant's `error` (such as `invalid_request`), else the status.
        return Err(
            match body.as_ref().and_then(|b| b["error"].as_str()).map(short) {
                Some(e) => HaError::HaRefused(e),
                None => status_error(status),
            },
        );
    }
    let body = body.ok_or_else(not_ha)?;
    let text = |k: &str| body[k].as_str().filter(|s| !s.is_empty()).map(Secret::from);
    let (Some(access_token), Some(refresh_token), Some(expires_in)) = (
        text("access_token"),
        text("refresh_token"),
        body["expires_in"].as_i64(),
    ) else {
        return Err(not_ha());
    };
    Ok(HaSessionFile {
        url: url.to_string(),
        username: username.to_string(),
        access_token,
        refresh_token,
        expires_at_ms: now_ms.saturating_add(expires_in.saturating_mul(1000)),
        // The caller says which login it is (`HaState::save`).
        made_by: MadeBy::Env,
    })
}

async fn post_step(client: &Client, url: &str, body: &Value) -> Result<Step, HaError> {
    let reply = client
        .post(url)
        .json(body)
        .send()
        .await
        .map_err(send_error)?;
    // Form errors come back as 200; any other status is a refusal.
    if !reply.status().is_success() {
        return Err(status_error(reply.status()));
    }
    let body = token_reply(reply)
        .await
        .map_err(|()| not_ha())?
        .ok_or_else(not_ha)?;
    let text = |k: &str| body[k].as_str().map(String::from);
    match body["type"].as_str() {
        Some("form") => Ok(Step::Form {
            flow_id: text("flow_id").ok_or_else(not_ha)?,
            step_id: text("step_id").ok_or_else(not_ha)?,
            error: body["errors"]["base"].as_str().map(short),
        }),
        Some("create_entry") => Ok(Step::Done {
            auth_code: text("result").map(Secret::from).ok_or_else(not_ha)?,
        }),
        Some("abort") => Ok(Step::Aborted {
            reason: body["reason"].as_str().map_or("abort".into(), short),
        }),
        _ => Err(not_ha()),
    }
}

/// A step that isn't the one asked for, by NERV OS's names for Home Assistant's errors and abort reasons.
fn refusal(step: Step) -> HaError {
    let reason = match step {
        Step::Form {
            error: Some(e),
            step_id,
            ..
        } => {
            if step_id == "mfa" && e == "invalid_code" {
                return HaError::WrongCode;
            }
            e
        }
        // A step this server doesn't support (or the first form again, without an error).
        Step::Form { step_id, .. } => step_id,
        Step::Aborted { reason } => reason,
        Step::Done { .. } => "login ended early".into(),
    };
    match reason.as_str() {
        "invalid_auth" => HaError::WrongLogin,
        "invalid_code" => HaError::WrongCode,
        "user_not_allowed" | "not_allowed" => HaError::UserNotAllowed,
        "login_expired" | "invalid_flow" => HaError::LoginExpired,
        _ => HaError::HaRefused(reason),
    }
}

/// 502, 503 and 504 are a proxy in front of a Home Assistant that is down or still starting: unreachable (the env
/// login retries those). Any other status is Home Assistant's refusal.
fn status_error(status: reqwest::StatusCode) -> HaError {
    match status.as_u16() {
        502..=504 => HaError::HaUnreachable,
        s => HaError::HaRefused(format!("HTTP {s}")),
    }
}

fn not_ha() -> HaError {
    HaError::HaRefused("not a Home Assistant reply".into())
}

/// Home Assistant's reason, cut to something that fits an error line.
fn short(s: &str) -> String {
    s.chars().take(80).collect()
}

/// A name that resolves to a refused address is `AddressNotAllowed` (never retried, unlike `ha_unreachable`); a
/// certificate failure is `tls_untrusted`; anything else on the way (DNS, connect, timeout, reset) is
/// `ha_unreachable`. rustls is not a direct dependency, so the certificate is found by its message in the chain.
fn send_error(e: reqwest::Error) -> HaError {
    let e = e.without_url();
    if is_not_allowed(&e) {
        log::line("request refused: address not allowed");
        return HaError::AddressNotAllowed;
    }
    let mut source: Option<&dyn std::error::Error> = Some(&e);
    while let Some(err) = source {
        if err.to_string().to_ascii_lowercase().contains("certificate") {
            log::line("request failed: certificate not trusted");
            return HaError::TlsUntrusted;
        }
        source = err.source();
    }
    let kind = if e.is_timeout() {
        "timed out"
    } else if e.is_connect() {
        "can't connect"
    } else {
        "no reply"
    };
    log::line(&format!("request failed: {kind}"));
    HaError::HaUnreachable
}
