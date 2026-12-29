pub mod accounts;
pub mod devices;
pub mod ha_options;
pub mod pictures;

use crate::slices::db::{self, Locked, StoreError};
use rusqlite::Connection;
use std::ops::{Deref, DerefMut};
use std::path::Path;
use tokio::sync::watch;

pub use crate::slices::db::SCHEMA_VERSION;
pub(crate) use crate::slices::db::{db_id_in as db_id, server_writer_in as server_writer};

/// `slices::db::Store` with the changes channel, until `records` owns it (plan 1 Task 4).
pub struct Store {
    db: db::Store,
    /// The newest `change_no`, for the changes channel.
    changes: watch::Sender<i64>,
}

impl Deref for Store {
    type Target = db::Store;
    fn deref(&self) -> &db::Store {
        &self.db
    }
}

/// The locked connection. Giving it back tells the subscribers when the newest `change_no` rose, so no write path
/// has to remember to.
pub struct StoreGuard<'a> {
    conn: Locked<'a>,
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
        match crate::slices::records::store::max_change_no(&self.conn) {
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
        Store::new(db::Store::open(path)?)
    }

    pub fn open_in_memory() -> Result<Store, StoreError> {
        Store::new(db::Store::open_in_memory()?)
    }

    fn new(db: db::Store) -> Result<Store, StoreError> {
        let changes = watch::Sender::new(crate::slices::records::store::max_change_no(&db.lock())?);
        Ok(Store { db, changes })
    }

    /// Recovers a poisoned lock (R29). Never hold the guard across an `.await`.
    pub fn lock(&self) -> StoreGuard<'_> {
        StoreGuard {
            conn: self.db.lock(),
            changes: &self.changes,
        }
    }

    /// The newest `change_no`; a reader that falls behind sees only the latest.
    pub fn subscribe_changes(&self) -> watch::Receiver<i64> {
        self.changes.subscribe()
    }
}
