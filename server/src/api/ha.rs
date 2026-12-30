//! The web app's Home Assistant (plan 6e): the login (`GET /api/v1/ha`, `POST /api/v1/ha/login`,
//! `POST /api/v1/ha/login/code`, `DELETE /api/v1/ha/session`), TRY AGAIN (`POST /api/v1/ha/retry`), the picker lists (`GET /api/v1/ha/options`) and the
//! allowlisted actions (`POST /api/v1/ha/actions`). Web session only: a device token gets 401.

use super::AppState;
use super::extract::{JsonBody, QueryParams};
use crate::api::error::ApiError;
use crate::slices::accounts::WebSession as Web;
use crate::slices::home_assistant::actions::{
    ActionError, RestAlarmStop, RestAlarmTest, WebAction, rest_alarm_stop_call,
    rest_alarm_test_call, to_service_call,
};
use crate::slices::home_assistant::client::HaCallError;
use crate::slices::home_assistant::login::HaError;
use crate::slices::home_assistant::options::{OptionKind, OptionsReply};
use crate::slices::home_assistant::secret::Secret;
use crate::slices::home_assistant::{Retry, log};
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

/// The request's web session still live (the owner checks it under the store lock): else 401.
fn require_session(state: &AppState, auth: &Web) -> Result<(), ApiError> {
    if state.slices.ha.session_live(auth, state.clock.now_ms())? {
        Ok(())
    } else {
        Err(ApiError::unauthorized())
    }
}

pub async fn status(_auth: Web, State(state): State<AppState>) -> Json<Value> {
    Json(state.slices.ha.status())
}

pub async fn login(
    auth: Web,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<LoginBody>,
) -> Result<Json<Value>, ApiError> {
    let result = state
        .slices
        .ha
        .web_login(
            &auth,
            &body.url,
            &body.username,
            &body.password,
            &*state.clock,
        )
        .await?;
    Ok(Json(json!({"result": result.as_str()})))
}

pub async fn code(
    auth: Web,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<CodeBody>,
) -> Result<Json<Value>, ApiError> {
    let result = state
        .slices
        .ha
        .web_code(&auth, &body.code, &*state.clock)
        .await?;
    Ok(Json(json!({"result": result.as_str()})))
}

pub async fn logout(auth: Web, State(state): State<AppState>) -> Result<StatusCode, ApiError> {
    state.slices.ha.logout(&auth, state.clock.clone()).await?;
    Ok(StatusCode::NO_CONTENT)
}

/// A call through the connection task that failed. Logged out → 409 `ha_logged_out`; no connection, still
/// connecting, or no answer within 10 s → 503 `ha_unreachable`; refused → 502 `ha_refused`, with the status' short
/// reason only (never a reply body); the web session ended before the call was sent → 401 `unauthorized`.
fn call_error(e: HaCallError) -> ApiError {
    match e {
        HaCallError::LoggedOut => ApiError::new(
            StatusCode::CONFLICT,
            "ha_logged_out",
            "log in to Home Assistant first",
        ),
        HaCallError::Unreachable | HaCallError::Timeout => ApiError::new(
            StatusCode::SERVICE_UNAVAILABLE,
            "ha_unreachable",
            "Home Assistant can't be reached",
        ),
        HaCallError::Refused { reason, .. } => {
            ApiError::new(StatusCode::BAD_GATEWAY, "ha_refused", reason)
        }
        HaCallError::SessionEnded => ApiError::unauthorized(),
    }
}

/// TRY AGAIN: tries to reach Home Assistant now (the env login, or the connection), then answers once that attempt
/// ended (up to 15 s) with what it did; the page reads the status after it. At most one attempt per 5 s.
pub async fn retry(auth: Web, State(state): State<AppState>) -> Result<Json<Value>, ApiError> {
    require_session(&state, &auth)?;
    let alive = state.slices.ha.session_check(&auth, state.clock.clone());
    let done = state.slices.ha.retry(state.clock.clone(), alive).await;
    if done == Retry::SessionEnded {
        return Err(ApiError::unauthorized());
    }
    // Again after the wait (up to 20 s): a session that ended meanwhile gets nothing.
    require_session(&state, &auth)?;
    Ok(Json(json!({"result": done.as_str()})))
}

#[derive(Deserialize)]
pub struct OptionsQuery {
    kind: Option<String>,
    refresh: Option<String>,
}

pub async fn options(
    auth: Web,
    State(state): State<AppState>,
    QueryParams(q): QueryParams<OptionsQuery>,
) -> Result<Json<OptionsReply>, ApiError> {
    let kind = q
        .kind
        .as_deref()
        .and_then(OptionKind::parse)
        .ok_or_else(|| {
            ApiError::new(
                StatusCode::BAD_REQUEST,
                "bad_kind",
                "kind is media_player, light, presence, action or notify",
            )
        })?;
    let refresh = q.refresh.as_deref() == Some("1");
    // Checked at dispatch and again before replying (read-only: a fetch that waits in the queue changes nothing).
    require_session(&state, &auth)?;
    let reply = state
        .slices
        .ha
        .options
        .list(&state.ha_client, &*state.clock, kind, refresh)
        .await
        .map_err(call_error)?;
    // Again after the fetch (up to 10 s): a session that ended meanwhile gets nothing.
    require_session(&state, &auth)?;
    Ok(Json(reply))
}

pub async fn action(
    auth: Web,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<WebAction>,
) -> Result<StatusCode, ApiError> {
    let call = to_service_call(&body).map_err(|e| match e {
        ActionError::NotAllowed => {
            // Without the value: it is whatever the page sent.
            log::line("action refused: not allowed");
            ApiError::new(
                StatusCode::UNPROCESSABLE_ENTITY,
                "not_allowed",
                "not an allowed media command or trigger",
            )
        }
        ActionError::BadAction(why) => {
            ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, "bad_action", why)
        }
        // Not from an action: only the rest alarm test names speakers.
        ActionError::BadIds => bad_speakers(),
    })?;
    // The web session may have ended while the body was read, or end while the call waits in the connection task's
    // queue: checked now, and again by the task just before it sends (an ended session sends nothing: 401).
    require_session(&state, &auth)?;
    let alive = state.slices.ha.session_check(&auth, state.clock.clone());
    state
        .ha_client
        .call_while(call, alive)
        .await
        .map_err(call_error)?;
    Ok(StatusCode::NO_CONTENT)
}

/// SEND TEST of the Speaker rest alarm (GLOSSARY "Rest alarm on Home Assistant"): the sound on the media player now,
/// through the server's own login, from `WORKOUTD_PUBLIC_URL` (never the request's Host). At most one per 3 s (429).
pub async fn rest_alarm_test(
    auth: Web,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<RestAlarmTest>,
) -> Result<StatusCode, ApiError> {
    let base_url = state.slices.ha.public_url.as_deref().ok_or_else(|| {
        ApiError::new(
            StatusCode::CONFLICT,
            "no_public_url",
            "set WORKOUTD_PUBLIC_URL on the server to its network address",
        )
    })?;
    let call = rest_alarm_test_call(&body, base_url).map_err(|e| match e {
        ActionError::NotAllowed => ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "not_allowed",
            "not a media player",
        ),
        ActionError::BadAction(why) => {
            ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, "bad_action", why)
        }
        ActionError::BadIds => bad_speakers(),
    })?;
    require_session(&state, &auth)?;
    let taken_ms = state.clock.now_ms();
    if !state.slices.ha.take_rest_alarm_test(taken_ms) {
        return Err(ApiError::new(
            StatusCode::TOO_MANY_REQUESTS,
            "rate_limited",
            "one test every 3 s",
        ));
    }
    let alive = state.slices.ha.session_check(&auth, state.clock.clone());
    // A call never sent gives its slot back: logged out, the session gone, or refused before sending (status 0).
    // Not after a timeout or a lost connection, which may have reached Home Assistant and be playing.
    if let Err(e) = state.ha_client.call_while(call, alive).await {
        let is_unsent = matches!(
            e,
            HaCallError::LoggedOut
                | HaCallError::SessionEnded
                | HaCallError::Refused { status: 0, .. }
        );
        if is_unsent {
            state.slices.ha.release_rest_alarm_test(taken_ms);
        }
        return Err(call_error(e));
    }
    log::line("rest alarm test sent");
    Ok(StatusCode::NO_CONTENT)
}

fn bad_speakers() -> ApiError {
    ApiError::new(
        StatusCode::UNPROCESSABLE_ENTITY,
        "bad_json",
        "entity_ids is 1 to 8 media players, none twice",
    )
}

/// STOP TEST (GLOSSARY "Stop test"): `media_stop` on the speakers the test plays on, through the server's own login.
/// No rate limit: a stop is never louder.
pub async fn rest_alarm_test_stop(
    auth: Web,
    State(state): State<AppState>,
    JsonBody(body): JsonBody<RestAlarmStop>,
) -> Result<StatusCode, ApiError> {
    let call = rest_alarm_stop_call(&body).map_err(|e| match e {
        ActionError::NotAllowed => ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "not_allowed",
            "not a media player",
        ),
        ActionError::BadAction(_) | ActionError::BadIds => bad_speakers(),
    })?;
    require_session(&state, &auth)?;
    let alive = state.slices.ha.session_check(&auth, state.clock.clone());
    state
        .ha_client
        .call_while(call, alive)
        .await
        .map_err(call_error)?;
    log::line("rest alarm test stopped");
    Ok(StatusCode::NO_CONTENT)
}
