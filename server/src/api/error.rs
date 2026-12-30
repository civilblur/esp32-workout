use crate::slices::db::StoreError;
use axum::Json;
use axum::http::StatusCode;
use axum::response::{IntoResponse, Response};
use serde_json::{Value, json};

#[derive(Debug)]
pub struct ApiError {
    pub status: StatusCode,
    pub code: &'static str,
    pub detail: String,
    pub index: Option<usize>,
    /// The data key a content fault names (`bad_text`, `bad_value`).
    pub field: Option<String>,
}

impl ApiError {
    pub fn new(status: StatusCode, code: &'static str, detail: impl Into<String>) -> ApiError {
        ApiError {
            status,
            code,
            detail: detail.into(),
            index: None,
            field: None,
        }
    }
    pub fn with_index(mut self, i: usize) -> ApiError {
        self.index = Some(i);
        self
    }
    pub fn with_field(mut self, field: Option<String>) -> ApiError {
        self.field = field;
        self
    }
    /// The cause is for the log, never for the reply.
    pub fn internal() -> ApiError {
        ApiError::new(
            StatusCode::INTERNAL_SERVER_ERROR,
            "internal",
            "internal error",
        )
    }
    pub fn unauthorized() -> ApiError {
        ApiError::new(
            StatusCode::UNAUTHORIZED,
            "unauthorized",
            "authentication required",
        )
    }
}

impl IntoResponse for ApiError {
    fn into_response(self) -> Response {
        let mut body = json!({"error": self.code, "detail": self.detail});
        if let (Some(i), Value::Object(m)) = (self.index, &mut body) {
            m.insert("index".into(), json!(i));
        }
        if let (Some(f), Value::Object(m)) = (self.field, &mut body) {
            m.insert("field".into(), json!(f));
        }
        (self.status, Json(body)).into_response()
    }
}

impl From<StoreError> for ApiError {
    fn from(e: StoreError) -> Self {
        eprintln!("internal error: {e}");
        ApiError::internal()
    }
}
