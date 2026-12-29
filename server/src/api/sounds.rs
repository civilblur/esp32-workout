//! `GET /api/v1/sounds/{name}/{seconds}.wav`: a rest alarm sound ringing for that many seconds (1–30), for the Speaker
//! rest alarm on Home Assistant (GLOSSARY "Rest alarm on Home Assistant"). No auth: Home Assistant's media player
//! fetches it, and it holds nothing but the notes every copy of the web app carries.

use super::extract::PathParam;
use crate::error::ApiError;
use crate::sounds::{MAX_RING_S, RENDERS, get_cached, put_cached, render_wav, sound_name};
use axum::body::Bytes;
use axum::http::{HeaderValue, StatusCode, header};
use axum::response::{IntoResponse, Response};

fn not_found() -> ApiError {
    ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such sound")
}

/// A known sound for that long: from the cache, else drawn (at most `MAX_RENDERS` at once; another is 503 `busy`)
/// and kept. HEAD is answered the same way, so it costs no more.
pub async fn sound(
    PathParam((name, file)): PathParam<(String, String)>,
) -> Result<Response, ApiError> {
    let ring_s = file
        .strip_suffix(".wav")
        .filter(|n| !n.is_empty() && n.len() <= 2 && n.bytes().all(|b| b.is_ascii_digit()))
        .and_then(|n| n.parse::<u32>().ok())
        .filter(|n| (1..=MAX_RING_S).contains(n))
        .ok_or_else(not_found)?;
    let sound = sound_name(&name).ok_or_else(not_found)?;
    let bytes = match get_cached(sound, ring_s) {
        Some(bytes) => bytes,
        None => {
            let _permit = RENDERS.try_acquire().map_err(|_| {
                ApiError::new(
                    StatusCode::SERVICE_UNAVAILABLE,
                    "busy",
                    "sounds are being drawn, try again",
                )
            })?;
            let drawn = tokio::task::spawn_blocking(move || render_wav(sound, ring_s))
                .await
                .map_err(|_| {
                    ApiError::new(
                        StatusCode::INTERNAL_SERVER_ERROR,
                        "internal",
                        "the sound was not drawn",
                    )
                })?
                .ok_or_else(not_found)?;
            let bytes = Bytes::from(drawn);
            put_cached(sound, ring_s, bytes.clone());
            bytes
        }
    };
    Ok((
        [
            (header::CONTENT_TYPE, HeaderValue::from_static("audio/wav")),
            (
                header::CACHE_CONTROL,
                HeaderValue::from_static("public, max-age=3600"),
            ),
            (
                header::X_CONTENT_TYPE_OPTIONS,
                HeaderValue::from_static("nosniff"),
            ),
        ],
        bytes,
    )
        .into_response())
}
