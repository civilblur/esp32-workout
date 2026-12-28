//! `GET /api/v1/sounds/{name}/{seconds}.wav`: the Speaker rest alarm's sound for Home Assistant's media player.
mod common;
use common::{Auth, TestApp};

#[tokio::test]
async fn a_sound_rings_for_the_seconds_asked_without_auth() {
    let app = TestApp::new();
    for (name, seconds) in [
        ("chime", 10),
        ("pulse", 5),
        ("bell", 30),
        ("triple_beep", 1),
    ] {
        let r = app
            .call(
                "GET",
                &format!("/api/v1/sounds/{name}/{seconds}.wav"),
                None,
                &Auth::None,
            )
            .await;
        assert_eq!(r.status, 200, "{name}");
        assert_eq!(r.headers["content-type"], "audio/wav");
        assert_eq!(&r.bytes[0..4], b"RIFF");
        assert_eq!(&r.bytes[8..12], b"WAVE");
        // 44 bytes of header, then 16-bit mono samples at 44.1 kHz.
        assert_eq!(r.bytes.len(), 44 + seconds * 44_100 * 2, "{name}");
        assert!(r.headers.contains_key("x-server-time-ms"));
    }
}

#[tokio::test]
async fn head_answers_without_the_samples() {
    let r = TestApp::new()
        .call("HEAD", "/api/v1/sounds/chime/10.wav", None, &Auth::None)
        .await;
    assert_eq!(r.status, 200);
    assert_eq!(r.headers["content-type"], "audio/wav");
    assert!(r.bytes.is_empty());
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
