//! The web app (ruling W15): the Vite build in `web/dist`, or the placeholder page when there is none, so
//! `cargo test` needs no npm.

use crate::api::error::ApiError;
use axum::http::{HeaderValue, Method, StatusCode, Uri, header};
use axum::response::{IntoResponse, Response};
use rust_embed::{EmbeddedFile, RustEmbed};

#[derive(RustEmbed)]
#[folder = "web/dist/"]
#[allow_missing = true]
struct App;

#[derive(RustEmbed)]
#[folder = "web/placeholder/"]
struct Placeholder;

const INDEX: &str = "index.html";
/// Vite names these by their content.
const HASHED: &str = "assets/";
const FOR_GOOD: &str = "public, max-age=31536000, immutable";
const CSP: &str = "default-src 'self'; img-src 'self' data: blob:; media-src 'self' data: blob:; \
style-src 'self' 'unsafe-inline'; font-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; \
base-uri 'self'; form-action 'self'";

/// R32: every non-`/api` GET serves the web app (but `/.well-known/…`); anything else is a JSON 404.
pub async fn fallback(method: Method, uri: Uri) -> Response {
    let path = uri.path();
    let is_api = path == "/api" || path.starts_with("/api/");
    // An MCP client's OAuth discovery after a 401 gets a plain "not found", not the web page.
    let is_well_known = path == "/.well-known" || path.starts_with("/.well-known/");
    if method != Method::GET || is_api || is_well_known {
        return not_found("no such path");
    }
    serve_embedded::<App>(path)
        .or_else(|| serve_embedded::<Placeholder>(path))
        .unwrap_or_else(|| not_found("no page"))
}

/// One GET from the files of `E`: the file itself; else a 404 when the path names a file (under `assets/`, or
/// with an extension); else `index.html`, for the app's own router. `None` when `E` has no `index.html`.
pub fn serve_embedded<E: RustEmbed>(path: &str) -> Option<Response> {
    let index = E::get(INDEX)?;
    let path = path.trim_start_matches('/');
    if !path.is_empty() && path != INDEX {
        if let Some(file) = E::get(path) {
            return Some(reply(path, file));
        }
        let name = path.rsplit('/').next().unwrap_or(path);
        if path.starts_with(HASHED) || name.contains('.') {
            return Some(not_found("no such file"));
        }
    }
    Some(reply(INDEX, index))
}

fn reply(path: &str, file: EmbeddedFile) -> Response {
    let mime = file.metadata.mimetype();
    let html = mime.starts_with("text/html");
    let content_type =
        HeaderValue::from_str(mime).unwrap_or(HeaderValue::from_static("application/octet-stream"));
    let body = if path == INDEX {
        String::from_utf8_lossy(&file.data)
            .replace("__VERSION__", env!("CARGO_PKG_VERSION"))
            .into_bytes()
    } else {
        file.data.into_owned()
    };
    let cache = if path.starts_with(HASHED) {
        FOR_GOOD
    } else {
        "no-cache"
    };
    let mut response = (
        [
            (header::CONTENT_TYPE, content_type),
            (header::CACHE_CONTROL, HeaderValue::from_static(cache)),
            (
                header::X_CONTENT_TYPE_OPTIONS,
                HeaderValue::from_static("nosniff"),
            ),
            (
                header::REFERRER_POLICY,
                HeaderValue::from_static("same-origin"),
            ),
        ],
        body,
    )
        .into_response();
    if html {
        response.headers_mut().insert(
            header::CONTENT_SECURITY_POLICY,
            HeaderValue::from_static(CSP),
        );
    }
    response
}

fn not_found(detail: &'static str) -> Response {
    ApiError::new(StatusCode::NOT_FOUND, "not_found", detail).into_response()
}
