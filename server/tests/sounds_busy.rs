//! `GET /api/v1/sounds/…`: a file asked again comes from the cache; while `MAX_RENDERS` files are being drawn, a new one
//! is 503 `busy`. Its own test binary: the render permits and the cache are the process's.
mod common;
use common::{Auth, TestApp};
use workoutd::sounds::{MAX_RENDERS, RENDERS};

#[tokio::test]
async fn a_cached_file_needs_no_render_and_a_new_one_waits_for_none() {
    let app = TestApp::new();
    let first = app
        .call("GET", "/api/v1/sounds/bell/7.wav", None, &Auth::None)
        .await;
    assert_eq!(first.status, 200);
    // Every render permit taken, as by a flood of other files.
    let held = RENDERS.try_acquire_many(MAX_RENDERS as u32).unwrap();
    let again = app
        .call("GET", "/api/v1/sounds/bell/7.wav", None, &Auth::None)
        .await;
    assert_eq!(again.status, 200, "from the cache");
    assert_eq!(again.bytes, first.bytes);
    let head = app
        .call("HEAD", "/api/v1/sounds/bell/7.wav", None, &Auth::None)
        .await;
    assert_eq!(head.status, 200);
    let new = app
        .call("GET", "/api/v1/sounds/bell/8.wav", None, &Auth::None)
        .await;
    assert_eq!(
        (new.status, new.json["error"].as_str()),
        (503, Some("busy"))
    );
    // An unknown sound is still 404, before any permit.
    let unknown = app
        .call("GET", "/api/v1/sounds/gong/8.wav", None, &Auth::None)
        .await;
    assert_eq!(unknown.status, 404);
    drop(held);
    let new = app
        .call("GET", "/api/v1/sounds/bell/8.wav", None, &Auth::None)
        .await;
    assert_eq!(new.status, 200);
}
