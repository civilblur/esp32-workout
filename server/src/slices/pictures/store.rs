//! Uploaded exercise pictures, kept in the database so the backups carry them. None is ever deleted.

use crate::ids::sha256_hex;
use crate::slices::db::{StoreError, WriteTx};
use rusqlite::{Connection, OptionalExtension, params};

/// A picture's id is made of its bytes, so the same picture is stored once.
pub(super) fn id_of(bytes: &[u8]) -> String {
    sha256_hex(bytes)[..32].to_string()
}

/// Stores `bytes` unless they are already stored. Returns their id and whether they are new.
pub(super) fn put(
    c: &WriteTx<'_>,
    bytes: &[u8],
    now_ms: i64,
) -> Result<(String, bool), StoreError> {
    let id = id_of(bytes);
    let added = c.execute(
        "INSERT INTO pictures (id, bytes, created_at_ms) VALUES (?1, ?2, ?3) \
         ON CONFLICT(id) DO NOTHING",
        params![id, bytes, now_ms],
    )?;
    Ok((id, added == 1))
}

pub(super) fn get(c: &Connection, id: &str) -> Result<Option<Vec<u8>>, StoreError> {
    Ok(
        c.query_row("SELECT bytes FROM pictures WHERE id = ?1", [id], |r| {
            r.get(0)
        })
        .optional()?,
    )
}

/// The size of all stored pictures together.
pub(super) fn total_bytes(c: &Connection) -> Result<i64, StoreError> {
    Ok(c.query_row(
        "SELECT coalesce(sum(length(bytes)), 0) FROM pictures",
        [],
        |r| r.get(0),
    )?)
}

/// A picture of `len` zero bytes under `id`, for the size-limit tests (no bytes pass through the test).
#[cfg(test)]
pub(super) fn put_zeros_for_tests(c: &WriteTx<'_>, id: &str, len: i64) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO pictures (id, bytes, created_at_ms) VALUES (?1, zeroblob(?2), 0)",
        params![id, len],
    )?;
    Ok(())
}
