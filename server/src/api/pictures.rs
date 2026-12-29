//! Exercise pictures: the web app uploads a JPEG, and the web app and the device read it by its id.

use super::AppState;
use super::extract::{JpegBody, PathParam};
use crate::api::auth::AnyAuth;
use crate::api::error::ApiError;
use crate::ids::is_id;
use crate::protocol::PictureResponse;
use crate::slices::accounts::WebSession;
use crate::slices::pictures::PictureError;
use axum::Json;
use axum::extract::State;
use axum::http::{StatusCode, header};
use axum::response::IntoResponse;

pub async fn upload(
    auth: WebSession,
    State(state): State<AppState>,
    JpegBody(bytes): JpegBody,
) -> Result<(StatusCode, Json<PictureResponse>), ApiError> {
    let (picture_id, added) = state
        .slices
        .pictures
        .upload(&bytes, &auth)
        .map_err(|e| match e {
            PictureError::BadPicture => ApiError::new(
                StatusCode::UNPROCESSABLE_ENTITY,
                "bad_picture",
                "the body is not a JPEG",
            ),
            PictureError::Full => ApiError::new(
                StatusCode::INSUFFICIENT_STORAGE,
                "pictures_full",
                "no room for another picture",
            ),
            PictureError::Unauthorized => ApiError::unauthorized(),
            PictureError::Store(e) => e.into(),
        })?;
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
        state.slices.pictures.read(&id)?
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
