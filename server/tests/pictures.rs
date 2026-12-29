//! Exercise pictures: `POST /api/v1/pictures` and `GET /api/v1/pictures/{id}`.

mod common;

use axum::body::Body;
use axum::http::Request;
use common::*;
use http_body_util::BodyExt;
use tower::ServiceExt;
use workoutd::api::router;
use workoutd::ids::sha256_hex;
use workoutd::protocol::{MAX_PICTURE_BYTES, MAX_PICTURES_BYTES};
use workoutd::slices::db::seams::with_connection;
use workoutd::slices::pictures::seams as pictures;

/// The smallest thing that passes for a JPEG: its first and last marker.
const JPEG: &[u8] = &[0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, b'J', b'F', 0xFF, 0xD9];

/// A JPEG of `len` bytes (at least 7), told apart by `n`.
fn jpeg_of(len: usize, n: u16) -> Vec<u8> {
    let mut b = vec![0u8; len];
    b[..3].copy_from_slice(&[0xFF, 0xD8, 0xFF]);
    b[3..5].copy_from_slice(&n.to_be_bytes());
    b[len - 2..].copy_from_slice(&[0xFF, 0xD9]);
    b
}

async fn upload(app: &TestApp, auth: &Auth, content_type: &str, bytes: &[u8]) -> Resp {
    app.call_raw(
        "POST",
        "/api/v1/pictures",
        content_type,
        bytes.to_vec(),
        auth,
    )
    .await
}

async fn signed_in() -> (TestApp, Auth) {
    let app = TestApp::new();
    let cookie = Auth::Cookie(app.account_cookie().await);
    (app, cookie)
}

fn total(app: &TestApp) -> i64 {
    pictures::total_bytes(&app.state.slices.pictures).unwrap()
}

#[tokio::test]
async fn upload_and_read_back() {
    let (app, cookie) = signed_in().await;
    let r = upload(&app, &cookie, "image/jpeg", JPEG).await;
    assert_eq!(r.status, 201, "{}", r.text);
    let id = sha256_hex(JPEG)[..32].to_string();
    assert_eq!(r.json, serde_json::json!({ "picture_id": id }));

    // `TestApp::call` reads replies as text, so the bytes come from the router itself.
    let Auth::Cookie(pair) = &cookie else {
        unreachable!()
    };
    let req = Request::builder()
        .uri(format!("/api/v1/pictures/{id}"))
        .header("cookie", pair.as_str())
        .body(Body::empty())
        .unwrap();
    let resp = router(app.state.clone()).oneshot(req).await.unwrap();
    assert_eq!(resp.status(), 200);
    let headers = resp.headers();
    assert_eq!(headers["content-type"], "image/jpeg");
    assert_eq!(
        headers["cache-control"],
        "private, max-age=31536000, immutable"
    );
    assert_eq!(headers["x-content-type-options"], "nosniff");
    assert!(headers.contains_key("x-server-time-ms"));
    let body = resp.into_body().collect().await.unwrap().to_bytes();
    assert_eq!(&body[..], JPEG);
}

#[tokio::test]
async fn a_device_reads_a_picture() {
    let (app, cookie) = signed_in().await;
    let Auth::Cookie(pair) = &cookie else {
        unreachable!()
    };
    let token = Auth::Bearer(app.pair_with_cookie(pair, "board").await);
    let r = upload(&app, &cookie, "image/jpeg", JPEG).await;
    let id = r.json["picture_id"].as_str().unwrap();
    let r = app
        .call("GET", &format!("/api/v1/pictures/{id}"), None, &token)
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let r = app
        .call("GET", &format!("/api/v1/pictures/{id}"), None, &Auth::None)
        .await;
    assert_eq!(r.status, 401, "{}", r.text);
}

#[tokio::test]
async fn same_bytes_same_id() {
    let (app, cookie) = signed_in().await;
    let first = upload(&app, &cookie, "image/jpeg", JPEG).await;
    let second = upload(&app, &cookie, "image/jpeg", JPEG).await;
    assert_eq!((first.status, second.status), (201, 200), "{}", second.text);
    assert_eq!(first.json, second.json);
    let rows: i64 = with_connection(&app.state.slices.db, |c| {
        c.query_row("SELECT count(*) FROM pictures", [], |r| r.get(0))
    })
    .unwrap();
    assert_eq!(rows, 1);
}

#[tokio::test]
async fn needs_jpeg_type() {
    let (app, cookie) = signed_in().await;
    // The last one is over the size limit too: the type is checked before the body is read.
    let big = jpeg_of(MAX_PICTURE_BYTES + 1, 0);
    for (content_type, bytes) in [
        ("image/png", JPEG),
        ("text/plain", JPEG),
        ("", JPEG),
        ("text/plain", &big[..]),
    ] {
        let r = upload(&app, &cookie, content_type, bytes).await;
        assert_eq!(r.status, 415, "{content_type}: {}", r.text);
        assert_eq!(r.json["error"], "not_jpeg");
    }
    assert_eq!(total(&app), 0);
}

#[tokio::test]
async fn needs_web_auth() {
    let app = TestApp::new();
    let token = Auth::Bearer(app.device_token("board").await);
    for auth in [Auth::None, token] {
        let r = upload(&app, &auth, "image/jpeg", JPEG).await;
        assert_eq!(r.status, 401, "{}", r.text);
        assert_eq!(r.json["error"], "unauthorized");
    }
    assert_eq!(total(&app), 0);
}

#[tokio::test]
async fn bad_bytes() {
    let (app, cookie) = signed_in().await;
    let png: &[u8] = &[0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A];
    let cut_short = &JPEG[..JPEG.len() - 1];
    for bytes in [png, cut_short, &[]] {
        let r = upload(&app, &cookie, "image/jpeg", bytes).await;
        assert_eq!(r.status, 422, "{bytes:?}: {}", r.text);
        assert_eq!(r.json["error"], "bad_picture");
    }
    assert_eq!(total(&app), 0);
}

#[tokio::test]
async fn too_large() {
    let (app, cookie) = signed_in().await;
    let r = upload(
        &app,
        &cookie,
        "image/jpeg",
        &jpeg_of(MAX_PICTURE_BYTES + 1, 0),
    )
    .await;
    assert_eq!(r.status, 413, "{}", r.text);
    assert_eq!(r.json["error"], "too_large");
    assert_eq!(total(&app), 0);

    let r = upload(&app, &cookie, "image/jpeg", &jpeg_of(MAX_PICTURE_BYTES, 0)).await;
    assert_eq!(r.status, 201, "{}", r.text);
}

#[tokio::test]
async fn full() {
    let (app, cookie) = signed_in().await;
    // Rows up to the limit less one small picture.
    {
        let rows = MAX_PICTURES_BYTES / MAX_PICTURE_BYTES as i64;
        for n in 0..rows {
            let len = if n == 0 {
                MAX_PICTURE_BYTES - JPEG.len()
            } else {
                MAX_PICTURE_BYTES
            };
            pictures::put_now(&app.state.slices.pictures, &jpeg_of(len, n as u16)).unwrap();
        }
    }

    // Exactly at the limit still fits.
    let r = upload(&app, &cookie, "image/jpeg", JPEG).await;
    assert_eq!(r.status, 201, "{}", r.text);
    assert_eq!(total(&app), MAX_PICTURES_BYTES);

    let r = upload(&app, &cookie, "image/jpeg", &jpeg_of(7, 0)).await;
    assert_eq!(r.status, 507, "{}", r.text);
    assert_eq!(r.json["error"], "pictures_full");
    assert_eq!(total(&app), MAX_PICTURES_BYTES);

    // A picture already stored adds nothing.
    let r = upload(&app, &cookie, "image/jpeg", JPEG).await;
    assert_eq!(r.status, 200, "{}", r.text);
}

#[tokio::test]
async fn unknown_or_malformed_id_is_404() {
    let (app, cookie) = signed_in().await;
    upload(&app, &cookie, "image/jpeg", JPEG).await;
    let upper = sha256_hex(JPEG)[..32].to_uppercase();
    for id in [hex_id(1), upper, "abc".to_string(), "g".repeat(32)] {
        let r = app
            .call("GET", &format!("/api/v1/pictures/{id}"), None, &cookie)
            .await;
        assert_eq!(r.status, 404, "{id}: {}", r.text);
        assert_eq!(r.json["error"], "not_found");
    }
}
