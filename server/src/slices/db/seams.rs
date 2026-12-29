//! Test seams of `db` (spec "Test seams"): what the integration tests need and no adapter may do. Nothing in `src/`
//! uses them (boundary rule 6).

use super::{Store, StoreError};
use rusqlite::Connection;

/// Runs `f` on the locked connection.
pub fn with_connection<T>(s: &Store, f: impl FnOnce(&Connection) -> T) -> T {
    f(&s.lock())
}

pub fn meta_get(s: &Store, key: &str) -> Result<Option<String>, StoreError> {
    super::meta_get(&s.lock(), key)
}

pub fn meta_set(s: &Store, key: &str, value: &str) -> Result<(), StoreError> {
    super::meta_set(&s.lock(), key, value)
}

pub fn schema_version(s: &Store) -> Result<i64, StoreError> {
    super::schema_version(&s.lock())
}
