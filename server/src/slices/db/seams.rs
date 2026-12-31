//! Test seams of `db` (spec "Test seams"): what the integration tests need and no adapter may do. Nothing in `src/`
//! uses them (boundary rule 6).

use super::{Store, StoreError};
use rusqlite::Connection;

/// Runs `f` on the locked connection, writable (a test may write what no owner would).
pub fn with_connection<T>(s: &Store, f: impl FnOnce(&Connection) -> T) -> T {
    let l = s.lock();
    let _w = super::Writable::on(&l).expect("query_only off for the seam");
    f(&l)
}

pub fn meta_get(s: &Store, key: &str) -> Result<Option<String>, StoreError> {
    super::meta_get(&s.lock(), key)
}

pub fn meta_set(s: &Store, key: &str, value: &str) -> Result<(), StoreError> {
    let l = s.lock();
    let _w = super::Writable::on(&l)?;
    super::meta_set(&l, key, value)
}

/// The content digest of the store (bookkeeping left out), as hex.
pub fn digest(s: &Store) -> Result<String, StoreError> {
    Ok(super::backup::store_digest(s)?
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect())
}

pub fn schema_version(s: &Store) -> Result<i64, StoreError> {
    super::schema_version(&s.lock())
}

/// Runs one statement through `Locked::bookkeeping` (its authorizer on): how many rows it changed.
pub fn bookkeeping_now(s: &Store, sql: &str) -> Result<usize, StoreError> {
    s.lock().bookkeeping(|b| Ok(b.execute(sql, [])?))
}

/// Runs one statement through `Locked::write` with one change log entry (`records`/`test`, by `test`).
pub fn logged_execute_now(s: &Store, now_ms: i64, sql: &str) -> Result<usize, StoreError> {
    s.lock().write(now_ms, |tx| {
        let n = tx.execute(sql, [])?;
        let change = super::Change {
            owner: super::Owner::Records,
            kind: "test",
            by: "test".into(),
            body: serde_json::Value::Null,
        };
        Ok::<_, StoreError>((n, vec![change]))
    })
}
