//! `GET /api/v1/sounds/{name}/{seconds}.wav`: a rest alarm sound ringing for that many seconds (1–30), for the Speaker
//! rest alarm on Home Assistant (GLOSSARY "Rest alarm on Home Assistant"). No auth: Home Assistant's media player
//! fetches it, and it holds nothing but the notes every copy of the web app carries.

use super::extract::PathParam;
use crate::api::error::ApiError;
use crate::slices::sounds::{MAX_RING_S, sound_file, sound_name};
use axum::body::{Body, Bytes};
use axum::http::{HeaderValue, StatusCode, header};
use axum::response::{IntoResponse, Response};

fn not_found() -> ApiError {
    ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such sound")
}

/// A known sound for that long, from the sounds drawn at the server's start (`sounds::prepare`): its header, then a
/// slice of the samples, nothing drawn or copied per request. HEAD takes the same path.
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
    let (head, data) = sound_file(sound, ring_s);
    let length = head.len() + data.len();
    let chunks = [head, data].map(Ok::<Bytes, std::convert::Infallible>);
    Ok((
        [
            (header::CONTENT_TYPE, HeaderValue::from_static("audio/wav")),
            (header::CONTENT_LENGTH, HeaderValue::from(length)),
            (
                header::CACHE_CONTROL,
                HeaderValue::from_static("public, max-age=3600"),
            ),
            (
                header::X_CONTENT_TYPE_OPTIONS,
                HeaderValue::from_static("nosniff"),
            ),
        ],
        Body::from_stream(futures_util::stream::iter(chunks)),
    )
        .into_response())
}
