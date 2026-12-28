pub mod accounts;
pub mod backup;
pub mod devices;
pub mod ha_options;
pub mod pictures;
pub mod records;

use crate::error::StoreError;
use crate::ids::random_hex;
use rusqlite::{Connection, OptionalExtension};
use std::ops::{Deref, DerefMut};
use std::path::Path;
use std::sync::{Mutex, MutexGuard};
use tokio::sync::watch;

pub const SCHEMA_VERSION: i64 = 2;

const MIGRATIONS: &[(i64, &str)] = &[
    (1, include_str!("../../migrations/0001_init.sql")),
    (2, include_str!("../../migrations/0002_pictures.sql")),
];

pub struct Store {
    conn: Mutex<Connection>,
    /// The newest `change_no`, for the changes channel.
    changes: watch::Sender<i64>,
}

/// The locked connection. Giving it back tells the subscribers when the newest `change_no` rose, so no write path
/// has to remember to.
pub struct StoreGuard<'a> {
    conn: MutexGuard<'a, Connection>,
    changes: &'a watch::Sender<i64>,
}

impl Deref for StoreGuard<'_> {
    type Target = Connection;
    fn deref(&self) -> &Connection {
        &self.conn
    }
}

impl DerefMut for StoreGuard<'_> {
    fn deref_mut(&mut self) -> &mut Connection {
        &mut self.conn
    }
}

impl Drop for StoreGuard<'_> {
    fn drop(&mut self) {
        // Still locked, so the numbers are told in order. A transaction cannot outlive the guard: all is committed.
        match records::max_change_no(&self.conn) {
            Ok(newest) => {
                self.changes.send_if_modified(|told| {
                    let rose = newest > *told;
                    if rose {
                        *told = newest;
                    }
                    rose
                });
            }
            Err(e) => eprintln!("changes channel: {e}"),
        }
    }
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
        let changes = watch::Sender::new(records::max_change_no(&conn)?);
        Ok(Store {
            conn: Mutex::new(conn),
            changes,
        })
    }

    /// Recovers a poisoned lock (R29). Never hold the guard across an `.await`.
    pub fn lock(&self) -> StoreGuard<'_> {
        StoreGuard {
            conn: self.conn.lock().unwrap_or_else(|e| e.into_inner()),
            changes: &self.changes,
        }
    }

    /// The newest `change_no`; a reader that falls behind sees only the latest.
    pub fn subscribe_changes(&self) -> watch::Receiver<i64> {
        self.changes.subscribe()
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
