//! MCP tokens. Only the SHA-256 of a token is stored; a removed token keeps its row.

use super::TokenRow;
use crate::slices::db::StoreError;
use rusqlite::{Connection, OptionalExtension, params};

pub(super) fn count_live(c: &Connection) -> Result<usize, StoreError> {
    Ok(c.query_row(
        "SELECT COUNT(*) FROM mcp_tokens WHERE revoked_at_ms IS NULL",
        [],
        |r| r.get::<_, i64>(0),
    )? as usize)
}

pub(super) fn create(
    c: &Connection,
    name: &str,
    token_hash: &str,
    now_ms: i64,
) -> Result<i64, StoreError> {
    c.execute(
        "INSERT INTO mcp_tokens (name, token_hash, created_at_ms) VALUES (?1, ?2, ?3)",
        params![name, token_hash, now_ms],
    )?;
    Ok(c.last_insert_rowid())
}

/// The id of the live token with this hash.
pub(super) fn by_hash(c: &Connection, token_hash: &str) -> Result<Option<i64>, StoreError> {
    Ok(c.query_row(
        "SELECT id FROM mcp_tokens WHERE token_hash = ?1 AND revoked_at_ms IS NULL",
        [token_hash],
        |r| r.get(0),
    )
    .optional()?)
}

pub(super) fn touch(c: &Connection, id: i64, now_ms: i64) -> Result<(), StoreError> {
    c.execute(
        "UPDATE mcp_tokens SET last_used_ms = ?1 WHERE id = ?2",
        params![now_ms, id],
    )?;
    Ok(())
}

/// The live tokens, oldest first.
pub(super) fn list(c: &Connection) -> Result<Vec<TokenRow>, StoreError> {
    let mut st = c.prepare(
        "SELECT id, name, created_at_ms, last_used_ms FROM mcp_tokens \
         WHERE revoked_at_ms IS NULL ORDER BY id",
    )?;
    let rows = st.query_map([], |r| {
        Ok(TokenRow {
            id: r.get(0)?,
            name: r.get(1)?,
            created_at_ms: r.get(2)?,
            last_used_ms: r.get(3)?,
        })
    })?;
    Ok(rows.collect::<Result<Vec<_>, _>>()?)
}

pub(super) fn is_live(c: &Connection, id: i64) -> Result<bool, StoreError> {
    Ok(c.query_row(
        "SELECT COUNT(*) FROM mcp_tokens WHERE id = ?1 AND revoked_at_ms IS NULL",
        [id],
        |r| r.get::<_, i64>(0),
    )? > 0)
}

/// False when there is no such token. Removing twice keeps the first time.
pub(super) fn revoke(c: &Connection, id: i64, now_ms: i64) -> Result<bool, StoreError> {
    c.execute(
        "UPDATE mcp_tokens SET revoked_at_ms = ?1 WHERE id = ?2 AND revoked_at_ms IS NULL",
        params![now_ms, id],
    )?;
    Ok(
        c.query_row("SELECT COUNT(*) FROM mcp_tokens WHERE id = ?1", [id], |r| {
            r.get::<_, i64>(0)
        })? > 0,
    )
}
