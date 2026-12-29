use crate::api::error::ApiError;
use axum::body::Bytes;
use axum::extract::rejection::{JsonRejection, QueryRejection};
use axum::extract::{FromRequest, FromRequestParts, Path, Query, Request};
use axum::http::request::Parts;
use axum::http::{StatusCode, header};
use serde::de::DeserializeOwned;

pub struct JsonBody<T>(pub T);
pub struct QueryParams<T>(pub T);

impl<T: DeserializeOwned, S: Send + Sync> FromRequest<S> for JsonBody<T> {
    type Rejection = ApiError;

    async fn from_request(req: Request, state: &S) -> Result<Self, ApiError> {
        match axum::Json::<T>::from_request(req, state).await {
            Ok(axum::Json(v)) => Ok(JsonBody(v)),
            Err(r) => Err(map_json(r)),
        }
    }
}

fn map_json(r: JsonRejection) -> ApiError {
    let status = r.status();
    let detail = r.body_text();
    match status {
        StatusCode::UNSUPPORTED_MEDIA_TYPE => ApiError::new(status, "not_json", detail),
        StatusCode::PAYLOAD_TOO_LARGE => ApiError::new(status, "too_large", detail),
        _ => ApiError::new(status, "bad_json", detail),
    }
}

/// A body sent as `image/jpeg`. Any other type is refused before the body is read, which also stops another
/// site's form: it cannot send this type without a preflight.
pub struct JpegBody(pub Bytes);

impl<S: Send + Sync> FromRequest<S> for JpegBody {
    type Rejection = ApiError;

    async fn from_request(req: Request, state: &S) -> Result<Self, ApiError> {
        let is_jpeg = req
            .headers()
            .get(header::CONTENT_TYPE)
            .and_then(|v| v.to_str().ok())
            .is_some_and(|v| v.eq_ignore_ascii_case("image/jpeg"));
        if !is_jpeg {
            return Err(ApiError::new(
                StatusCode::UNSUPPORTED_MEDIA_TYPE,
                "not_jpeg",
                "send the picture as image/jpeg",
            ));
        }
        match Bytes::from_request(req, state).await {
            Ok(b) => Ok(JpegBody(b)),
            Err(r) if r.status() == StatusCode::PAYLOAD_TOO_LARGE => {
                Err(ApiError::new(r.status(), "too_large", r.body_text()))
            }
            Err(r) => Err(ApiError::new(r.status(), "bad_picture", r.body_text())),
        }
    }
}

impl<T: DeserializeOwned, S: Send + Sync> FromRequestParts<S> for QueryParams<T> {
    type Rejection = ApiError;

    async fn from_request_parts(parts: &mut Parts, state: &S) -> Result<Self, ApiError> {
        match Query::<T>::from_request_parts(parts, state).await {
            Ok(Query(v)) => Ok(QueryParams(v)),
            Err(r) => Err(map_query(r)),
        }
    }
}

fn map_query(r: QueryRejection) -> ApiError {
    ApiError::new(StatusCode::BAD_REQUEST, "bad_query", r.body_text())
}

/// A path parameter that does not parse is "no such resource": 404 in the error shape.
pub struct PathParam<T>(pub T);

impl<T: DeserializeOwned + Send, S: Send + Sync> FromRequestParts<S> for PathParam<T> {
    type Rejection = ApiError;

    async fn from_request_parts(parts: &mut Parts, state: &S) -> Result<Self, ApiError> {
        match Path::<T>::from_request_parts(parts, state).await {
            Ok(Path(v)) => Ok(PathParam(v)),
            Err(_) => Err(ApiError::new(
                StatusCode::NOT_FOUND,
                "not_found",
                "no such resource",
            )),
        }
    }
}
