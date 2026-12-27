pub mod accounts;
pub mod backup;
pub mod devices;
pub mod ha_options;
pub mod pictures;
pub mod records;

use crate::error::StoreError;
use crate::ids::random_hex;
use rusqlite::{Connection, OptionalExtension};
use std::path::Path;
use std::sync::{Mutex, MutexGuard};

pub const SCHEMA_VERSION: i64 = 2;

const MIGRATIONS: &[(i64, &str)] = &[
    (1, include_str!("../../migrations/0001_init.sql")),
    (2, include_str!("../../migrations/0002_pictures.sql")),
];

pub struct Store {
    conn: Mutex<Connection>,
}

impl Store {
    pub fn open(path: &Path) -> Result<Store, StoreError> {
        Store::init(Connection::open(path)?)
    }

    pub fn open_in_memory() -> Result<Store, StoreError> {
        Store::init(Connection::open_in_memory()?)
    }

    fn init(mut conn: Connection) -> Result<Store, StoreError> {
        // journal_mode answers with a row, so read it back (in-memory databases stay "memory").
        let _: String = conn.query_row("PRAGMA journal_mode = WAL", [], |r| r.get(0))?;
        conn.execute_batch("PRAGMA synchronous = FULL; PRAGMA foreign_keys = ON;")?;
        let current = schema_version(&conn)?;
        if current > SCHEMA_VERSION {
            return Err(StoreError::Migration(format!(
                "database is version {current}, this server knows up to {SCHEMA_VERSION}"
            )));
        }
        for (n, sql) in MIGRATIONS.iter().filter(|(n, _)| *n > current) {
            let tx = conn.transaction()?;
            tx.execute_batch(sql)?;
            tx.execute_batch(&format!("PRAGMA user_version = {n}"))?;
            tx.commit()?;
        }
        // Made here when absent: a new database, or a restored backup copy (which holds none).
        db_id(&conn)?;
        Ok(Store {
            conn: Mutex::new(conn),
        })
    }

    /// Recovers a poisoned lock (R29). Never hold the guard across an `.await`.
    pub fn lock(&self) -> MutexGuard<'_, Connection> {
        self.conn.lock().unwrap_or_else(|e| e.into_inner())
    }
}

pub fn schema_version(c: &Connection) -> Result<i64, StoreError> {
    Ok(c.query_row("PRAGMA user_version", [], |r| r.get(0))?)
}

pub fn meta_get(c: &Connection, key: &str) -> Result<Option<String>, StoreError> {
    Ok(
        c.query_row("SELECT value FROM meta WHERE key = ?1", [key], |r| r.get(0))
            .optional()?,
    )
}

pub fn meta_set(c: &Connection, key: &str, value: &str) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO meta (key, value) VALUES (?1, ?2) \
         ON CONFLICT(key) DO UPDATE SET value = excluded.value",
        [key, value],
    )?;
    Ok(())
}

pub fn server_writer(c: &Connection) -> Result<String, StoreError> {
    if let Some(w) = meta_get(c, "server_writer")? {
        return Ok(w);
    }
    let w = random_hex(16);
    meta_set(c, "server_writer", &w)?;
    Ok(w)
}

/// The database's random id, sent in the sync replies: a device that meets another one syncs again from the start.
pub fn db_id(c: &Connection) -> Result<String, StoreError> {
    if let Some(id) = meta_get(c, "db_id")? {
        return Ok(id);
    }
    let id = random_hex(16);
    meta_set(c, "db_id", &id)?;
    Ok(id)
}
