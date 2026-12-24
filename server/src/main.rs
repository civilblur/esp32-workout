use std::sync::Arc;
use workoutd::api::{AppState, router};
use workoutd::clock::SystemClock;
use workoutd::store::Store;

#[tokio::main]
async fn main() {
    let store = Store::open_in_memory().expect("open store");
    let state = AppState::new(store, Arc::new(SystemClock));
    if state.setup_token_generated
        && let Some(t) = state.setup_token.lock().unwrap().as_ref()
    {
        // The one secret ever logged: the owner reads it from `docker logs` to create the first account.
        eprintln!("setup token: {t}");
    }
    let app = router(state);
    let addr = "127.0.0.1:8787";
    let listener = tokio::net::TcpListener::bind(addr).await.expect("bind");
    eprintln!("workoutd listening on {addr}");
    axum::serve(listener, app).await.expect("serve");
}
