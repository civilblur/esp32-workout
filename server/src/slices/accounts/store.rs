//! Accounts and web sessions (R23–R25). Only hashes are stored: of passwords (PHC) and of session tokens.

use crate::slices::db::{Bookkeeping, StoreError, WriteTx};
use rusqlite::{Connection, OptionalExtension, params};

pub(super) fn count(c: &Connection) -> Result<i64, StoreError> {
    Ok(c.query_row("SELECT COUNT(*) FROM accounts", [], |r| r.get(0))?)
}

/// `Ok(None)` when the (already lowercased) name is taken.
pub(super) fn create(
    c: &WriteTx<'_>,
    username: &str,
    password_hash: &str,
    now_ms: i64,
) -> Result<Option<i64>, StoreError> {
    let n = c.execute(
        "INSERT OR IGNORE INTO accounts (username, password_hash, created_at_ms) VALUES (?1, ?2, ?3)",
        params![username, password_hash, now_ms],
    )?;
    Ok(if n == 0 {
        None
    } else {
        Some(c.last_insert_rowid())
    })
}

/// The account id and its password hash.
pub(super) fn find(c: &Connection, username: &str) -> Result<Option<(i64, String)>, StoreError> {
    Ok(c.query_row(
        "SELECT id, password_hash FROM accounts WHERE username = ?1",
        [username],
        |r| Ok((r.get(0)?, r.get(1)?)),
    )
    .optional()?)
}

pub(super) fn list(c: &Connection) -> Result<Vec<String>, StoreError> {
    let mut st = c.prepare("SELECT username FROM accounts ORDER BY username")?;
    let rows = st.query_map([], |r| r.get(0))?;
    Ok(rows.collect::<Result<Vec<String>, _>>()?)
}

pub(super) fn create_session(
    c: &Bookkeeping<'_>,
    account_id: i64,
    token_hash: &str,
    expires_at_ms: i64,
) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO web_sessions (token_hash, account_id, expires_at_ms) VALUES (?1, ?2, ?3)",
        params![token_hash, account_id, expires_at_ms],
    )?;
    Ok(())
}

/// The account id, user name and expiry of a live (unexpired) session.
pub(super) fn session_account(
    c: &Connection,
    token_hash: &str,
    now_ms: i64,
) -> Result<Option<(i64, String, i64)>, StoreError> {
    Ok(c.query_row(
        "SELECT a.id, a.username, s.expires_at_ms FROM web_sessions s JOIN accounts a ON a.id = s.account_id \
             WHERE s.token_hash = ?1 AND s.expires_at_ms > ?2",
        params![token_hash, now_ms],
        |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
    )
    .optional()?)
}

pub(super) fn delete_session(c: &Bookkeeping<'_>, token_hash: &str) -> Result<(), StoreError> {
    c.execute(
        "DELETE FROM web_sessions WHERE token_hash = ?1",
        [token_hash],
    )?;
    Ok(())
}

/// Deletes the expired sessions; returns their token hashes.
pub(super) fn purge_expired_sessions(
    c: &Bookkeeping<'_>,
    now_ms: i64,
) -> Result<Vec<String>, StoreError> {
    let mut st =
        c.prepare("DELETE FROM web_sessions WHERE expires_at_ms <= ?1 RETURNING token_hash")?;
    let rows = st.query_map([now_ms], |r| r.get(0))?;
    Ok(rows.collect::<Result<Vec<String>, _>>()?)
}

pub(super) fn password_hash(c: &Connection, account_id: i64) -> Result<Option<String>, StoreError> {
    Ok(c.query_row(
        "SELECT password_hash FROM accounts WHERE id = ?1",
        [account_id],
        |r| r.get(0),
    )
    .optional()?)
}

pub(super) fn name_and_hash(
    c: &Connection,
    account_id: i64,
) -> Result<Option<(String, String)>, StoreError> {
    Ok(c.query_row(
        "SELECT username, password_hash FROM accounts WHERE id = ?1",
        [account_id],
        |r| Ok((r.get(0)?, r.get(1)?)),
    )
    .optional()?)
}

pub(super) fn set_password(c: &WriteTx<'_>, account_id: i64, phc: &str) -> Result<(), StoreError> {
    c.execute(
        "UPDATE accounts SET password_hash = ?1 WHERE id = ?2",
        params![phc, account_id],
    )?;
    Ok(())
}

/// The token hashes of the account's sessions; none when no account has this name.
pub(super) fn session_hashes(c: &Connection, username: &str) -> Result<Vec<String>, StoreError> {
    let mut st = c.prepare(
        "SELECT s.token_hash FROM web_sessions s JOIN accounts a ON a.id = s.account_id WHERE a.username = ?1",
    )?;
    let rows = st.query_map([username], |r| r.get(0))?;
    Ok(rows.collect::<Result<Vec<String>, _>>()?)
}

/// Ends every session of the account but the one with `keep_hash`; returns their token hashes.
pub(super) fn delete_other_sessions(
    c: &WriteTx<'_>,
    account_id: i64,
    keep_hash: &str,
) -> Result<Vec<String>, StoreError> {
    let mut st = c.prepare(
        "DELETE FROM web_sessions WHERE account_id = ?1 AND token_hash <> ?2 RETURNING token_hash",
    )?;
    let rows = st.query_map(params![account_id, keep_hash], |r| r.get(0))?;
    Ok(rows.collect::<Result<Vec<String>, _>>()?)
}

/// False when no account has this (lowercased) name. Its sessions go with it (ON DELETE CASCADE). The id may be
/// given to the next account made: whoever held it across an `.await` checks again before writing.
pub(super) fn remove(c: &WriteTx<'_>, username: &str) -> Result<bool, StoreError> {
    Ok(c.execute("DELETE FROM accounts WHERE username = ?1", [username])? > 0)
}

/// A replayed account, with the id it had (spec "Replay").
pub(super) fn insert_with_id(
    c: &WriteTx<'_>,
    id: i64,
    username: &str,
    password_hash: &str,
    created_at_ms: i64,
) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO accounts (id, username, password_hash, created_at_ms) VALUES (?1, ?2, ?3, ?4)",
        params![id, username, password_hash, created_at_ms],
    )?;
    Ok(())
}

/// A replayed removal: by id (its sessions and MCP tokens go by cascade).
pub(super) fn remove_by_id(c: &WriteTx<'_>, id: i64) -> Result<(), StoreError> {
    c.execute("DELETE FROM accounts WHERE id = ?1", [id])?;
    Ok(())
}

/// Ends every web session; returns how many.
pub(super) fn delete_all_sessions(c: &Bookkeeping<'_>) -> Result<usize, StoreError> {
    Ok(c.execute("DELETE FROM web_sessions", [])?)
}

/// Every account row, for the replay tests.
#[cfg(test)]
pub(super) fn rows_for_tests(c: &Connection) -> Vec<(i64, String, String, i64)> {
    let mut st = c
        .prepare("SELECT id, username, password_hash, created_at_ms FROM accounts ORDER BY id")
        .unwrap();
    st.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect()
}
