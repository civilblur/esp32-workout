//! MCP tokens. Only the SHA-256 of a token is stored; a removed token keeps its row. Each row names the account that
//! made it (`account_id`, cascade-deleted with the account) and that account's password stamp at the time.

use crate::slices::db::{Bookkeeping, StoreError, WriteTx};
use rusqlite::{Connection, OptionalExtension, params};

/// A token row that is not removed. Whether its account still holds it is the slice's check.
pub(super) struct Stored {
    pub id: i64,
    pub name: String,
    pub account_id: i64,
    pub account_stamp: String,
    pub created_at_ms: i64,
    pub last_used_ms: Option<i64>,
}

pub(super) fn create(
    c: &WriteTx<'_>,
    name: &str,
    account_id: i64,
    account_stamp: &str,
    token_hash: &str,
    now_ms: i64,
) -> Result<i64, StoreError> {
    c.execute(
        "INSERT INTO mcp_tokens (name, account_id, account_stamp, token_hash, created_at_ms) \
         VALUES (?1, ?2, ?3, ?4, ?5)",
        params![name, account_id, account_stamp, token_hash, now_ms],
    )?;
    Ok(c.last_insert_rowid())
}

const COLUMNS: &str = "id, name, account_id, account_stamp, created_at_ms, last_used_ms";

fn row(r: &rusqlite::Row<'_>) -> rusqlite::Result<Stored> {
    Ok(Stored {
        id: r.get(0)?,
        name: r.get(1)?,
        account_id: r.get(2)?,
        account_stamp: r.get(3)?,
        created_at_ms: r.get(4)?,
        last_used_ms: r.get(5)?,
    })
}

/// The token with this hash, unless removed.
pub(super) fn by_hash(c: &Connection, token_hash: &str) -> Result<Option<Stored>, StoreError> {
    Ok(c.query_row(
        &format!(
            "SELECT {COLUMNS} FROM mcp_tokens WHERE token_hash = ?1 AND revoked_at_ms IS NULL"
        ),
        [token_hash],
        row,
    )
    .optional()?)
}

pub(super) fn touch(c: &Bookkeeping<'_>, id: i64, now_ms: i64) -> Result<(), StoreError> {
    c.execute(
        "UPDATE mcp_tokens SET last_used_ms = ?1 WHERE id = ?2",
        params![now_ms, id],
    )?;
    Ok(())
}

/// The tokens not removed, oldest first.
pub(super) fn not_removed(c: &Connection) -> Result<Vec<Stored>, StoreError> {
    let mut st = c.prepare(&format!(
        "SELECT {COLUMNS} FROM mcp_tokens WHERE revoked_at_ms IS NULL ORDER BY id"
    ))?;
    let rows = st.query_map([], row)?;
    Ok(rows.collect::<Result<Vec<_>, _>>()?)
}

/// (the token exists, this call revoked it). Removing twice keeps the first time.
pub(super) fn revoke(c: &WriteTx<'_>, id: i64, now_ms: i64) -> Result<(bool, bool), StoreError> {
    let revoked = c.execute(
        "UPDATE mcp_tokens SET revoked_at_ms = ?1 WHERE id = ?2 AND revoked_at_ms IS NULL",
        params![now_ms, id],
    )? > 0;
    let exists = c.query_row("SELECT COUNT(*) FROM mcp_tokens WHERE id = ?1", [id], |r| {
        r.get::<_, i64>(0)
    })? > 0;
    Ok((exists, revoked))
}

/// A replayed token, with the id it had (`sqlite_sequence` follows an explicit id).
#[allow(clippy::too_many_arguments)]
pub(super) fn insert_with_id(
    c: &WriteTx<'_>,
    id: i64,
    name: &str,
    account_id: i64,
    account_stamp: &str,
    token_hash: &str,
    created_at_ms: i64,
) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO mcp_tokens (id, name, account_id, account_stamp, token_hash, created_at_ms) \
         VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
        params![
            id,
            name,
            account_id,
            account_stamp,
            token_hash,
            created_at_ms
        ],
    )?;
    Ok(())
}

/// Every token row `(id, name, revoked_at_ms)`, for the replay tests.
#[cfg(test)]
pub(super) fn rows_for_tests(c: &Connection) -> Vec<(i64, String, Option<i64>)> {
    let mut st = c
        .prepare("SELECT id, name, revoked_at_ms FROM mcp_tokens ORDER BY id")
        .unwrap();
    st.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect()
}

/// The highest token id handed out so far (`sqlite_sequence`).
#[cfg(test)]
pub(super) fn sequence_for_tests(c: &Connection) -> i64 {
    c.query_row(
        "SELECT seq FROM sqlite_sequence WHERE name = 'mcp_tokens'",
        [],
        |r| r.get(0),
    )
    .unwrap()
}
