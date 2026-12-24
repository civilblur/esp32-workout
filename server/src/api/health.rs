use axum::Json;
use serde_json::{Value, json};

pub async fn health() -> Json<Value> {
    Json(json!({"ok": true, "name": "SIBYL SYSTEM OS", "version": env!("CARGO_PKG_VERSION")}))
}
