use crate::error::ApiError;
use axum::http::{HeaderValue, Method, StatusCode, Uri, header};
use axum::response::{IntoResponse, Response};
use rust_embed::RustEmbed;

#[derive(RustEmbed)]
#[folder = "web/placeholder/"]
struct Assets;

/// R32: every non-`/api` GET serves the page; anything else is a JSON 404.
pub async fn fallback(method: Method, uri: Uri) -> Response {
    let path = uri.path();
    let is_api = path == "/api" || path.starts_with("/api/");
    if method != Method::GET || is_api {
        return ApiError::new(StatusCode::NOT_FOUND, "not_found", "no such path").into_response();
    }
    let Some(file) = Assets::get("index.html") else {
        return ApiError::new(StatusCode::NOT_FOUND, "not_found", "no page").into_response();
    };
    let html =
        String::from_utf8_lossy(&file.data).replace("__VERSION__", env!("CARGO_PKG_VERSION"));
    let mime = HeaderValue::from_str(file.metadata.mimetype())
        .unwrap_or(HeaderValue::from_static("text/html"));
    ([(header::CONTENT_TYPE, mime)], html).into_response()
}
