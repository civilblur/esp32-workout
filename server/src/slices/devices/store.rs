//! Paired devices (R23). Only the SHA-256 of a device token is stored.

use crate::slices::db::StoreError;
use rusqlite::{Connection, OptionalExtension, params};
use serde::Serialize;

#[derive(Debug, Serialize)]
pub struct DeviceRow {
    pub id: i64,
    pub name: String,
    pub created_at_ms: i64,
    pub last_seen_ms: Option<i64>,
    pub revoked: bool,
}

pub(super) fn create(
    c: &Connection,
    name: &str,
    token_hash: &str,
    now_ms: i64,
) -> Result<i64, StoreError> {
    c.execute(
        "INSERT INTO devices (name, token_hash, created_at_ms) VALUES (?1, ?2, ?3)",
        params![name, token_hash, now_ms],
    )?;
    Ok(c.last_insert_rowid())
}

/// The id of the device with this token hash, unless revoked.
pub(super) fn by_token(c: &Connection, token_hash: &str) -> Result<Option<i64>, StoreError> {
    Ok(c.query_row(
        "SELECT id FROM devices WHERE token_hash = ?1 AND revoked_at_ms IS NULL",
        [token_hash],
        |r| r.get(0),
    )
    .optional()?)
}

pub(super) fn name(c: &Connection, id: i64) -> Result<Option<String>, StoreError> {
    Ok(
        c.query_row("SELECT name FROM devices WHERE id = ?1", [id], |r| r.get(0))
            .optional()?,
    )
}

pub(super) fn touch(c: &Connection, id: i64, now_ms: i64) -> Result<(), StoreError> {
    c.execute(
        "UPDATE devices SET last_seen_ms = ?1 WHERE id = ?2",
        params![now_ms, id],
    )?;
    Ok(())
}

pub(super) fn list(c: &Connection) -> Result<Vec<DeviceRow>, StoreError> {
    let mut st = c.prepare(
        "SELECT id, name, created_at_ms, last_seen_ms, revoked_at_ms IS NOT NULL \
         FROM devices ORDER BY id",
    )?;
    let rows = st.query_map([], |r| {
        Ok(DeviceRow {
            id: r.get(0)?,
            name: r.get(1)?,
            created_at_ms: r.get(2)?,
            last_seen_ms: r.get(3)?,
            revoked: r.get(4)?,
        })
    })?;
    Ok(rows.collect::<Result<Vec<_>, _>>()?)
}

/// The device exists and is not revoked.
pub(super) fn is_live(c: &Connection, id: i64) -> Result<bool, StoreError> {
    Ok(c.query_row(
        "SELECT COUNT(*) FROM devices WHERE id = ?1 AND revoked_at_ms IS NULL",
        [id],
        |r| r.get::<_, i64>(0),
    )? > 0)
}

/// False when no such device. Revoking twice keeps the first revocation time.
pub(super) fn revoke(c: &Connection, id: i64, now_ms: i64) -> Result<bool, StoreError> {
    c.execute(
        "UPDATE devices SET revoked_at_ms = ?1 WHERE id = ?2 AND revoked_at_ms IS NULL",
        params![now_ms, id],
    )?;
    Ok(
        c.query_row("SELECT COUNT(*) FROM devices WHERE id = ?1", [id], |r| {
            r.get::<_, i64>(0)
        })? > 0,
    )
}
