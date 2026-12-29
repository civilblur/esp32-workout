//! The device extractor (R23, R40), until `devices` owns it (plan 1 Task 7).

use crate::api::AppState;
use crate::api::auth::{bearer, is_token};
use crate::api::error::ApiError;
use crate::ids::sha256_hex;
use crate::slices::devices::store as devices;
use axum::extract::FromRequestParts;
use axum::http::request::Parts;

pub struct DeviceAuth {
    pub device_id: i64,
}

// Legacy until plan 1 Task 7 (`devices::DeviceAuth`): the device is still paired.
impl crate::slices::db::sealed::Sealed for DeviceAuth {}

impl crate::slices::db::Credential for DeviceAuth {
    fn is_live(
        &self,
        r: &crate::slices::db::Reader<'_>,
        _now_ms: i64,
    ) -> Result<bool, crate::slices::db::StoreError> {
        devices::is_live(r.conn(), self.device_id)
    }

    fn id_scope(&self) -> String {
        format!("device:{}", self.device_id)
    }
}

pub(crate) fn device_from(parts: &Parts, state: &AppState) -> Result<DeviceAuth, ApiError> {
    let token = bearer(&parts.headers).ok_or_else(ApiError::unauthorized)?;
    if !is_token(token) {
        return Err(ApiError::unauthorized());
    }
    let hash = sha256_hex(token);
    let now = state.clock.now_ms();
    let conn = state.store.lock();
    let device_id = devices::by_token(&conn, &hash)?.ok_or_else(ApiError::unauthorized)?;
    devices::touch(&conn, device_id, now)?;
    Ok(DeviceAuth { device_id })
}

impl FromRequestParts<AppState> for DeviceAuth {
    type Rejection = ApiError;
    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> Result<Self, ApiError> {
        device_from(parts, state)
    }
}
