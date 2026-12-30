//! The latest Home Assistant options, stored whole (R36).

use crate::slices::db::{Bookkeeping, StoreError, WriteTx};
use rusqlite::{Connection, OptionalExtension, params};

/// A new body (logged by the caller).
pub(super) fn put_body(c: &WriteTx<'_>, body: &str, now_ms: i64) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO ha_options (id, body, updated_at_ms) VALUES (1, ?1, ?2) \
         ON CONFLICT(id) DO UPDATE SET body = excluded.body, updated_at_ms = excluded.updated_at_ms",
        params![body, now_ms],
    )?;
    Ok(())
}

pub(super) fn get(c: &Connection) -> Result<Option<(String, i64)>, StoreError> {
    Ok(c.query_row(
        "SELECT body, updated_at_ms FROM ha_options WHERE id = 1",
        [],
        |r| Ok((r.get(0)?, r.get(1)?)),
    )
    .optional()?)
}

/// The same body again: only its time moves (bookkeeping, not logged).
pub(super) fn touch(c: &Bookkeeping<'_>, now_ms: i64) -> Result<(), StoreError> {
    c.execute(
        "UPDATE ha_options SET updated_at_ms = ?1 WHERE id = 1",
        params![now_ms],
    )?;
    Ok(())
}
