//! Exercise pictures: the web app uploads a JPEG, and the web app and the device read it by its id.

use super::AppState;
use super::extract::{JpegBody, PathParam};
use crate::api::auth::{AnyAuth, require_session};
use crate::api::error::ApiError;
use crate::ids::is_id;
use crate::protocol::{MAX_PICTURES_BYTES, PictureResponse};
use crate::slices::accounts::WebSession;
use crate::slices::pictures::store as pictures;
use axum::Json;
use axum::extract::State;
use axum::http::{StatusCode, header};
use axum::response::IntoResponse;

pub async fn upload(
    auth: WebSession,
    State(state): State<AppState>,
    JpegBody(bytes): JpegBody,
) -> Result<(StatusCode, Json<PictureResponse>), ApiError> {
    // The first and last marker of a JPEG; the picture is not decoded.
    if !(bytes.starts_with(&[0xFF, 0xD8, 0xFF]) && bytes.ends_with(&[0xFF, 0xD9])) {
        return Err(ApiError::new(
            StatusCode::UNPROCESSABLE_ENTITY,
            "bad_picture",
            "the body is not a JPEG",
        ));
    }
    let now = state.clock.now_ms();
    // The session check (the body was read after auth), the size limit and the write under one lock (R29).
    let conn = state.store.lock();
    require_session(&conn, &auth, now)?;
    let is_new = pictures::get(&conn, &pictures::id_of(&bytes))?.is_none();
    if is_new && pictures::total_bytes(&conn)? + bytes.len() as i64 > MAX_PICTURES_BYTES {
        return Err(ApiError::new(
            StatusCode::INSUFFICIENT_STORAGE,
            "pictures_full",
            "no room for another picture",
        ));
    }
    let (picture_id, added) = pictures::put(&conn, &bytes, now)?;
    let status = if added {
        StatusCode::CREATED
    } else {
        StatusCode::OK
    };
    Ok((status, Json(PictureResponse { picture_id })))
}

pub async fn read(
    _auth: AnyAuth,
    State(state): State<AppState>,
    PathParam(id): PathParam<String>,
) -> Result<impl IntoResponse, ApiError> {
    let found = if is_id(&id) {
        pictures::get(&state.store.lock(), &id)?
    } else {
        None
    };
    let bytes = found
        .ok_or_else(|| ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such picture"))?;
    // An id names these bytes for good, so a reader may keep them.
    Ok((
        [
            (header::CONTENT_TYPE, "image/jpeg"),
            (
                header::CACHE_CONTROL,
                "private, max-age=31536000, immutable",
            ),
            (header::X_CONTENT_TYPE_OPTIONS, "nosniff"),
        ],
        bytes,
    ))
}
