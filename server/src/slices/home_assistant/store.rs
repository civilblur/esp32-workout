//! The latest Home Assistant options, stored whole (R36).

use crate::slices::db::StoreError;
use rusqlite::{Connection, OptionalExtension, params};

pub(super) fn put(c: &Connection, body: &str, now_ms: i64) -> Result<(), StoreError> {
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
