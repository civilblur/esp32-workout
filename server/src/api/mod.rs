use crate::clock::Clock;
use crate::store::Store;
use axum::Router;
use axum::routing::get;
use std::sync::Arc;

pub mod extract;
pub mod health;
pub mod web;

#[derive(Clone)]
pub struct AppState {
    pub store: Arc<Store>,
    pub clock: Arc<dyn Clock>,
}

impl AppState {
    pub fn new(store: Store, clock: Arc<dyn Clock>) -> AppState {
        AppState {
            store: Arc::new(store),
            clock,
        }
    }
}

pub fn router(state: AppState) -> Router {
    Router::new()
        .route("/api/v1/health", get(health::health))
        .fallback(web::fallback)
        .with_state(state)
}
