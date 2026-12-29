use crate::api::error::ApiError;
use crate::clock::Clock;
use crate::protocol::{MAX_BODY_BYTES, MAX_HA_OPTIONS_BYTES, MAX_PICTURE_BYTES};
use crate::slices::accounts::Accounts;
use crate::slices::devices::Devices;
use crate::slices::home_assistant::HaState;
use crate::slices::home_assistant::client::HaHandle;
use crate::slices::pictures::Pictures;
use crate::slices::records::Records;
use crate::slices::stats::Stats;
use crate::slices::streams::Streams;
use crate::store::Store;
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
    pub store: Arc<Store>,
    /// The owner of `records` and the changes channel.
    pub records: Arc<Records>,
    pub clock: Arc<dyn Clock>,
    /// Owner of devices and the pairing code.
    pub devices: Arc<Devices>,
    /// The data points behind the graphs.
    pub stats: Arc<Stats>,
    /// Owner of the uploaded exercise pictures.
    pub pictures: Arc<Pictures>,
    /// The open changes channel streams.
    pub streams: Arc<Streams>,
    /// Owner of accounts and web sessions, the login limiter and the setup token.
    pub accounts: Arc<Accounts>,
    /// The web Home Assistant login: its pending login, the env login and the session file.
    pub ha: Arc<HaState>,
    /// The Home Assistant connection task's handle (the same as `ha.connection`): status, events, calls. Its task
    /// runs once `start_ha` is called (`main`, and the tests that connect).
    pub ha_client: HaHandle,
}

/// Room for a user name, a password and a token; nothing on a credential route is bigger.
const CREDENTIALS_LIMIT: usize = 4096;
/// A Home Assistant action is an entity id and a command.
const HA_ACTION_LIMIT: usize = 4096;

impl AppState {
    pub fn new(store: Store, clock: Arc<dyn Clock>) -> AppState {
        let store = Arc::new(store);
        let ha = HaState::new(store.clone(), None, None);
        let records = Arc::new(Records::new(store.clone(), clock.clone()).expect("records open"));
        let stats = Arc::new(Stats::new(records.clone(), clock.clone()));
        let pictures = Arc::new(Pictures::new(store.clone(), clock.clone()));
        let streams = Arc::new(Streams::new(store.clone(), clock.clone()));
        let accounts = Accounts::new(
            store.clone(),
            clock.clone(),
            streams.clone(),
            std::env::var("WORKOUTD_SETUP_TOKEN").ok(),
        )
        .expect("accounts open");
        let devices = Arc::new(Devices::new(store.clone(), clock.clone(), streams.clone()));
        AppState {
            records,
            stats,
            pictures,
            accounts: Arc::new(accounts),
            store,
            clock,
            devices,
            streams,
            ha_client: ha.connection.clone(),
            ha: Arc::new(ha),
        }
    }

    /// The Home Assistant side with its data folder and the env login (`main`; tests that log in).
    pub fn with_ha(mut self, ha: HaState) -> AppState {
        self.ha_client = ha.connection.clone();
        self.ha = Arc::new(ha);
        self
    }

    /// Starts the Home Assistant connection task (once): it connects now when there is a session file, and after
    /// every login. Needs a tokio runtime.
    pub fn start_ha(&self) {
        crate::slices::home_assistant::client::spawn(
            self.ha.clone(),
            self.records.clone(),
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
        .route("/api/v1/sounds/{name}/{file}", get(sounds::sound))
        .route("/api/v1/stats/training-days", get(stats::training_days))
        .route("/api/v1/stats/muscle-groups", get(stats::muscle_groups))
        .route("/api/v1/stats/exercises", get(stats::exercises))
        .route("/api/v1/stats/exercises/{id}", get(stats::exercise))
        .fallback(web::fallback)
        // After the routes: it covers only those already added.
        .method_not_allowed_fallback(method_not_allowed)
        // Last, so it is outermost and covers the fallbacks too.
        .layer(map_response_with_state(state.clone(), server_time))
        .with_state(state)
}
