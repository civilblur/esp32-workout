use crate::auth::LoginLimiter;
use crate::clock::Clock;
use crate::store::Store;
use axum::Router;
use axum::routing::{get, post};
use std::sync::Arc;

pub mod accounts;
pub mod extract;
pub mod health;
pub mod web;

#[derive(Clone)]
pub struct AppState {
    pub store: Arc<Store>,
    pub clock: Arc<dyn Clock>,
    pub login_limiter: Arc<LoginLimiter>,
}

impl AppState {
    pub fn new(store: Store, clock: Arc<dyn Clock>) -> AppState {
        AppState {
            store: Arc::new(store),
            clock,
            login_limiter: Arc::new(LoginLimiter::new()),
        }
    }
}

pub fn router(state: AppState) -> Router {
    Router::new()
        .route("/api/v1/health", get(health::health))
        .route(
            "/api/v1/setup",
            get(accounts::setup_status).post(accounts::setup),
        )
        .route("/api/v1/login", post(accounts::login))
        .route("/api/v1/logout", post(accounts::logout))
        .route("/api/v1/me", get(accounts::me))
        .route(
            "/api/v1/accounts",
            get(accounts::list).post(accounts::create),
        )
        .fallback(web::fallback)
        .with_state(state)
}
