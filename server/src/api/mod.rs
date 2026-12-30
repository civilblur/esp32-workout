use crate::api::error::ApiError;
use crate::clock::Clock;
use crate::protocol::{MAX_BODY_BYTES, MAX_HA_OPTIONS_BYTES, MAX_PICTURE_BYTES};
use crate::slices::HaConfig;
use crate::slices::Slices;
use crate::slices::db::Store;
use crate::slices::home_assistant::HaState;
use crate::slices::home_assistant::client::HaHandle;
use axum::Router;
use axum::extract::{DefaultBodyLimit, State};
use axum::http::{HeaderValue, StatusCode};
use axum::middleware::map_response_with_state;
use axum::response::Response;
use axum::routing::{delete, get, post};
use std::sync::Arc;

pub mod accounts;
pub mod auth;
pub mod error;
pub mod extract;
pub mod ha;
pub mod health;
pub mod mcp_tokens;
pub mod pairing;
pub mod pictures;
pub mod records;
pub mod sounds;
pub mod stats;
pub mod stream;
pub mod sync;
pub mod web;

#[derive(Clone)]
pub struct AppState {
    /// Every slice: the handlers reach the data only through their entry points.
    pub slices: Slices,
    pub clock: Arc<dyn Clock>,
    /// The Home Assistant connection task's handle (the same as `slices.ha.connection`): status, events, calls. Its
    /// task runs once `start_ha` is called (`main`, and the tests that connect).
    pub ha_client: HaHandle,
}

/// Room for a user name, a password and a token; nothing on a credential route is bigger.
const CREDENTIALS_LIMIT: usize = 4096;
/// A Home Assistant action is an entity id and a command.
const HA_ACTION_LIMIT: usize = 4096;

impl AppState {
    /// A server over `store` with no Home Assistant settings: the tests' harness.
    pub fn new(store: Store, clock: Arc<dyn Clock>) -> AppState {
        let setup_token = std::env::var("WORKOUTD_SETUP_TOKEN").ok();
        let slices = Slices::new(store, clock.clone(), HaConfig::default(), setup_token)
            .expect("the slices open");
        AppState::from_slices(slices, clock)
    }

    pub fn from_slices(slices: Slices, clock: Arc<dyn Clock>) -> AppState {
        AppState {
            ha_client: slices.ha.connection.clone(),
            slices,
            clock,
        }
    }

    /// The Home Assistant side with its data folder and the env login (tests that log in).
    pub fn with_ha(mut self, ha: HaState) -> AppState {
        self.ha_client = ha.connection.clone();
        self.slices.ha = Arc::new(ha);
        self
    }

    /// Starts the Home Assistant connection task (once): it connects now when there is a session file, and after
    /// every login. Needs a tokio runtime.
    pub fn start_ha(&self) {
        crate::slices::home_assistant::client::spawn(
            self.slices.ha.clone(),
            self.slices.records.clone(),
            self.clock.clone(),
        );
    }
}

async fn method_not_allowed() -> ApiError {
    ApiError::new(
        StatusCode::METHOD_NOT_ALLOWED,
        "method_not_allowed",
        "method not allowed on this path",
    )
}

/// The web app counts against the server's clock (GLOSSARY "Server time"), so every reply carries it.
async fn server_time(State(state): State<AppState>, mut reply: Response) -> Response {
    reply
        .headers_mut()
        .insert("x-server-time-ms", HeaderValue::from(state.clock.now_ms()));
    reply
}

/// What the MCP endpoint may use: the MCP tokens, training and stats.
fn mcp_state(state: &AppState) -> crate::mcp::McpState {
    crate::mcp::McpState {
        access: state.slices.mcp_access.clone(),
        training: state.slices.training.clone(),
        stats: state.slices.stats.clone(),
    }
}

pub fn router(state: AppState) -> Router {
    Router::new()
        .route("/api/v1/health", get(health::health))
        .route(
            "/api/v1/setup",
            get(accounts::setup_status)
                .post(accounts::setup)
                .layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route(
            "/api/v1/login",
            post(accounts::login).layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route("/api/v1/logout", post(accounts::logout))
        .route("/api/v1/me", get(accounts::me))
        .route(
            "/api/v1/accounts",
            get(accounts::list)
                .post(accounts::create)
                .layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route("/api/v1/accounts/{username}", delete(accounts::remove))
        .route(
            "/api/v1/password",
            post(accounts::change_password).layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route("/api/v1/pairing-codes", post(pairing::issue_code))
        .route("/api/v1/pair", post(pairing::pair))
        .route("/api/v1/device", get(pairing::device))
        .route("/api/v1/devices", get(pairing::list))
        .route("/api/v1/devices/{id}", delete(pairing::revoke))
        .route(
            "/api/v1/mcp-tokens",
            get(mcp_tokens::list)
                .post(mcp_tokens::create)
                .layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route("/api/v1/mcp-tokens/{id}", delete(mcp_tokens::revoke))
        .route(
            "/api/v1/sync",
            post(sync::push).layer(DefaultBodyLimit::max(MAX_BODY_BYTES)),
        )
        .route("/api/v1/changes", get(sync::changes))
        .route("/api/v1/stream", get(stream::stream))
        .route(
            "/api/v1/records",
            post(records::write).layer(DefaultBodyLimit::max(MAX_BODY_BYTES)),
        )
        .route(
            "/api/v1/pictures",
            post(pictures::upload).layer(DefaultBodyLimit::max(MAX_PICTURE_BYTES)),
        )
        .route("/api/v1/pictures/{id}", get(pictures::read))
        .route(
            "/api/v1/ha-options",
            get(sync::get_ha_options)
                .put(sync::put_ha_options)
                .layer(DefaultBodyLimit::max(MAX_HA_OPTIONS_BYTES)),
        )
        .route("/api/v1/ha", get(ha::status))
        .route(
            "/api/v1/ha/login",
            post(ha::login).layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route(
            "/api/v1/ha/login/code",
            post(ha::code).layer(DefaultBodyLimit::max(CREDENTIALS_LIMIT)),
        )
        .route("/api/v1/ha/session", delete(ha::logout))
        .route("/api/v1/ha/retry", post(ha::retry))
        .route("/api/v1/ha/options", get(ha::options))
        .route(
            "/api/v1/ha/actions",
            post(ha::action).layer(DefaultBodyLimit::max(HA_ACTION_LIMIT)),
        )
        .route(
            "/api/v1/ha/rest-alarm-test",
            post(ha::rest_alarm_test).layer(DefaultBodyLimit::max(HA_ACTION_LIMIT)),
        )
        .route(
            "/api/v1/ha/rest-alarm-test/stop",
            post(ha::rest_alarm_test_stop).layer(DefaultBodyLimit::max(HA_ACTION_LIMIT)),
        )
        .route("/api/v1/sounds/{name}/{file}", get(sounds::sound))
        .route("/api/v1/stats/training-days", get(stats::training_days))
        .route("/api/v1/stats/muscle-groups", get(stats::muscle_groups))
        .route("/api/v1/stats/exercises", get(stats::exercises))
        .route("/api/v1/stats/exercises/{id}", get(stats::exercise))
        // The MCP endpoint: its own router and state (no `AppState`), mounted before the `server_time` layer so its
        // replies carry the server time too.
        .route_service("/mcp", crate::mcp::routes(mcp_state(&state)))
        .fallback(web::fallback)
        // After the routes: it covers only those already added.
        .method_not_allowed_fallback(method_not_allowed)
        // Last, so it is outermost and covers the fallbacks too.
        .layer(map_response_with_state(state.clone(), server_time))
        .with_state(state)
}
