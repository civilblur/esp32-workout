//! `GET /api/v1/sounds/{name}/{seconds}.wav`: the Speaker rest alarm's sound for Home Assistant's media player.
mod common;
use common::{Auth, TestApp};
use workoutd::slices::sounds::{SOUND_NAMES, served_samples};

#[tokio::test]
async fn every_length_of_every_sound_is_a_whole_wav_without_auth() {
    let app = TestApp::new();
    for name in SOUND_NAMES {
        for seconds in 1..=30u32 {
            let path = format!("/api/v1/sounds/{name}/{seconds}.wav");
            let r = app.call("GET", &path, None, &Auth::None).await;
            assert_eq!(r.status, 200, "{path}");
            assert_eq!(r.headers["content-type"], "audio/wav");
            let samples = served_samples(name, seconds);
            let data = samples * 2;
            assert_eq!(r.bytes.len(), 44 + data, "{path}");
            assert_eq!(
                r.headers["content-length"],
                (44 + data).to_string(),
                "{path}"
            );
            assert_eq!(&r.bytes[0..4], b"RIFF");
            assert_eq!(
                u32::from_le_bytes(r.bytes[4..8].try_into().unwrap()) as usize,
                36 + data
            );
            assert_eq!(&r.bytes[8..12], b"WAVE");
            assert_eq!(&r.bytes[36..40], b"data");
            assert_eq!(
                u32::from_le_bytes(r.bytes[40..44].try_into().unwrap()) as usize,
                data
            );
            // Whole rings only: within the asked length unless one ring is longer, and never past 30 s.
            assert!(samples <= 30 * 44_100, "{path}");
            assert!(
                samples <= seconds as usize * 44_100 || samples == served_samples(name, 1),
                "{path}"
            );
            assert!(r.headers.contains_key("x-server-time-ms"));
        }
    }
}

/// Over a real socket: the two-part body still goes with its Content-Length (players want it), not chunked.
#[tokio::test]
async fn the_file_goes_with_its_length_over_http() {
    let app = TestApp::new();
    let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    let router = workoutd::api::router(app.state.clone());
    tokio::spawn(async move { axum::serve(listener, router).await.unwrap() });
    let r = reqwest::get(format!("http://{addr}/api/v1/sounds/triple_beep/10.wav"))
        .await
        .unwrap();
    assert_eq!(r.status(), 200);
    let want = 44 + served_samples("triple_beep", 10) * 2;
    assert_eq!(r.content_length(), Some(want as u64));
    assert!(r.headers().get("transfer-encoding").is_none());
    assert_eq!(r.bytes().await.unwrap().len(), want);
}

#[tokio::test]
async fn head_answers_without_the_samples() {
    let r = TestApp::new()
        .call("HEAD", "/api/v1/sounds/chime/10.wav", None, &Auth::None)
        .await;
    assert_eq!(r.status, 200);
    assert_eq!(r.headers["content-type"], "audio/wav");
    assert!(r.bytes.is_empty());
    let get = TestApp::new()
        .call("GET", "/api/v1/sounds/chime/10.wav", None, &Auth::None)
        .await;
    assert_eq!(r.headers["content-length"], get.headers["content-length"]);
}

#[tokio::test]
async fn off_unknown_names_and_lengths_are_404() {
    let app = TestApp::new();
    for path in [
        "/api/v1/sounds/off/10.wav",
        "/api/v1/sounds/gong/10.wav",
        "/api/v1/sounds/Chime/10.wav",
        "/api/v1/sounds/chime/0.wav",
        "/api/v1/sounds/chime/31.wav",
        "/api/v1/sounds/chime/999999999999.wav",
        "/api/v1/sounds/chime/10",
        "/api/v1/sounds/chime/10.mp3",
        "/api/v1/sounds/chime/+5.wav",
        "/api/v1/sounds/chime/.wav",
        "/api/v1/sounds/chime",
    ] {
        let r = app.call("GET", path, None, &Auth::None).await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (404, Some("not_found")),
            "{path}"
        );
    }
    let r = app
        .call("POST", "/api/v1/sounds/chime/10.wav", None, &Auth::None)
        .await;
    assert_eq!(r.status, 405);
}
