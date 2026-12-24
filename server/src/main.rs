use std::sync::Arc;
use workoutd::api::{AppState, router};
use workoutd::clock::SystemClock;
use workoutd::store::Store;

#[tokio::main]
async fn main() {
    let store = Store::open_in_memory().expect("open store");
    let app = router(AppState::new(store, Arc::new(SystemClock)));
    let addr = "127.0.0.1:8787";
    let listener = tokio::net::TcpListener::bind(addr).await.expect("bind");
    eprintln!("workoutd listening on {addr}");
    axum::serve(listener, app).await.expect("serve");
}
