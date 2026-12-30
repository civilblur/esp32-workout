//! The store kernel: the one SQLite connection behind one lock, its migrations and `meta`, its errors, the daily
//! backup and the sealed `Credential`.
//!
//! **Lock order, everywhere:** Home Assistant's `pending` login slot → the store (`Store::lock`) → one of {the stream
//! hub, the pairing code, Home Assistant's session-file lock}. Nothing takes the store while holding one of the last
//! three; nothing takes two of the last three at once. No lock is held across an `.await` (R29); a poisoned lock is
//! recovered. One thread never takes the store twice: `lock` panics instead of deadlocking.

pub mod backup;
mod credential;
mod error;
mod lock;
pub mod seams;
#[cfg(test)]
pub(in crate::slices) mod test_support;

pub(in crate::slices) use credential::sealed;
pub use credential::{Credential, Reader};
pub use error::StoreError;
pub use lock::{LOCK_FILE, LockError, ServerLock};

use crate::ids::random_hex;
use rusqlite::{Connection, OptionalExtension};
use std::cell::RefCell;
use std::ops::{Deref, DerefMut};
use std::path::Path;
use std::sync::{Mutex, MutexGuard};

pub const SCHEMA_VERSION: i64 = 3;

const MIGRATIONS: &[(i64, &str)] = &[
    (1, include_str!("../../../migrations/0001_init.sql")),
    (2, include_str!("../../../migrations/0002_pictures.sql")),
    (3, include_str!("../../../migrations/0003_mcp_tokens.sql")),
];

/// The way back from a version (to the one below it), each only removing what its migration added: the copy of the
/// SQL lives beside the migration, so no table name is in a Rust string (boundary rule 3).
const DOWNGRADES: &[(i64, &str)] = &[(
    3,
    include_str!("../../../migrations/0003_mcp_tokens.down.sql"),
)];

thread_local! {
    /// The stores (their addresses) this thread holds the lock of.
    static HELD: RefCell<Vec<usize>> = const { RefCell::new(Vec::new()) };
}

pub struct Store {
    conn: Mutex<Connection>,
}

/// The locked connection. Not `Send`, so it cannot be held across an `.await` in a handler.
pub struct Locked<'a> {
    conn: MutexGuard<'a, Connection>,
    key: usize,
}

impl Deref for Locked<'_> {
    type Target = Connection;
    fn deref(&self) -> &Connection {
        &self.conn
    }
}

impl DerefMut for Locked<'_> {
    fn deref_mut(&mut self) -> &mut Connection {
        &mut self.conn
    }
}

impl Drop for Locked<'_> {
    fn drop(&mut self) {
        let key = self.key;
        // `try_with`: a guard dropped while the thread's locals are torn down has nothing left to tell.
        let _ = HELD.try_with(|held| {
            let mut held = held.borrow_mut();
            if let Some(i) = held.iter().rposition(|k| *k == key) {
                held.swap_remove(i);
            }
        });
    }
}

impl Store {
    pub fn open(path: &Path) -> Result<Store, StoreError> {
        Store::init(Connection::open(path)?)
    }

    pub fn open_in_memory() -> Result<Store, StoreError> {
        Store::init(Connection::open_in_memory()?)
    }

    /// `open` for the server: before the first migration of a database that already has a schema
    /// (`0 < user_version < SCHEMA_VERSION`), a whole copy goes to `<backup_dir>/workout-pre-v<SCHEMA_VERSION>-<day>.db`
    /// (0600, through a `.tmp` and a rename as the daily backup, so a second upgrade on one day replaces it). That
    /// name is not a daily backup's: `prune` never removes it and the daily skip never compares against it.
    pub fn open_for_server(path: &Path, backup_dir: &Path, day: &str) -> Result<Store, StoreError> {
        let conn = Connection::open(path)?;
        let current = schema_version(&conn)?;
        if 0 < current && current < SCHEMA_VERSION {
            let name = format!("workout-pre-v{SCHEMA_VERSION}-{day}.db");
            let copy = backup::copy_named(&conn, backup_dir, &name)?;
            eprintln!(
                "database is version {current}: copied to {} before the migration to {SCHEMA_VERSION}",
                copy.display()
            );
        }
        Store::init(conn)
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
        db_id_in(&conn)?;
        Ok(Store {
            conn: Mutex::new(conn),
        })
    }

    /// Recovers a poisoned lock (R29). Never hold the guard across an `.await`. Panics with "store lock taken twice
    /// on one thread" when this thread already holds this store: a plan or a credential check that calls an entry
    /// point fails in its first test instead of deadlocking.
    pub(in crate::slices) fn lock(&self) -> Locked<'_> {
        let key = self as *const Store as usize;
        HELD.with(|held| {
            if held.borrow().contains(&key) {
                panic!("store lock taken twice on one thread");
            }
        });
        let conn = self.conn.lock().unwrap_or_else(|e| e.into_inner());
        HELD.with(|held| held.borrow_mut().push(key));
        Locked { conn, key }
    }

    /// The database's random id, sent in the sync replies: a device that meets another one syncs again from the start.
    pub fn db_id(&self) -> Result<String, StoreError> {
        db_id_in(&self.lock())
    }

    /// The server's own writer id, made once.
    pub fn server_writer(&self) -> Result<String, StoreError> {
        server_writer_in(&self.lock())
    }
}

/// Takes the database at `path` down from its version to `to`, one step per down file, in one transaction, keeping
/// every record, set and account: each newer version only added a table. Needs the server lock, so it never runs
/// under a running server. Anything else (a version above this server's, a target at or above the current version, a
/// step without a down file, no file) is refused and changes nothing.
pub fn downgrade(path: &Path, to: i64, _lock: &ServerLock) -> Result<(), StoreError> {
    if !path.is_file() {
        return Err(StoreError::Migration(format!(
            "no database at {}",
            path.display()
        )));
    }
    let mut conn = Connection::open(path)?;
    let current = schema_version(&conn)?;
    let refuse = || {
        StoreError::Migration(format!(
            "cannot go from version {current} to {to}: this server goes down from {SCHEMA_VERSION} to {} at most",
            DOWNGRADES
                .iter()
                .map(|(from, _)| from - 1)
                .min()
                .unwrap_or(SCHEMA_VERSION)
        ))
    };
    if current > SCHEMA_VERSION || to >= current {
        return Err(refuse());
    }
    let mut steps = Vec::new();
    for from in (to + 1..=current).rev() {
        let sql = DOWNGRADES
            .iter()
            .find(|(f, _)| *f == from)
            .map(|(_, sql)| *sql)
            .ok_or_else(refuse)?;
        steps.push(sql);
    }
    let tx = conn.transaction()?;
    for sql in steps {
        tx.execute_batch(sql)?;
    }
    tx.execute_batch(&format!("PRAGMA user_version = {to}"))?;
    tx.commit()?;
    Ok(())
}

pub(in crate::slices) fn schema_version(c: &Connection) -> Result<i64, StoreError> {
    Ok(c.query_row("PRAGMA user_version", [], |r| r.get(0))?)
}

pub(in crate::slices) fn meta_get(c: &Connection, key: &str) -> Result<Option<String>, StoreError> {
    Ok(
        c.query_row("SELECT value FROM meta WHERE key = ?1", [key], |r| r.get(0))
            .optional()?,
    )
}

pub(in crate::slices) fn meta_set(
    c: &Connection,
    key: &str,
    value: &str,
) -> Result<(), StoreError> {
    c.execute(
        "INSERT INTO meta (key, value) VALUES (?1, ?2) \
         ON CONFLICT(key) DO UPDATE SET value = excluded.value",
        [key, value],
    )?;
    Ok(())
}

/// `Store::server_writer` on a connection already locked.
pub(in crate::slices) fn server_writer_in(c: &Connection) -> Result<String, StoreError> {
    if let Some(w) = meta_get(c, "server_writer")? {
        return Ok(w);
    }
    let w = random_hex(16);
    meta_set(c, "server_writer", &w)?;
    Ok(w)
}

/// `Store::db_id` on a connection already locked.
pub(in crate::slices) fn db_id_in(c: &Connection) -> Result<String, StoreError> {
    if let Some(id) = meta_get(c, "db_id")? {
        return Ok(id);
    }
    let id = random_hex(16);
    meta_set(c, "db_id", &id)?;
    Ok(id)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Arc;

    fn select_one(s: &Store) -> i64 {
        s.lock().query_row("SELECT 1", [], |r| r.get(0)).unwrap()
    }

    #[test]
    fn lock_recovers_after_a_panic() {
        let s = Arc::new(Store::open_in_memory().unwrap());
        let held = s.clone();
        let r = std::thread::spawn(move || {
            let _guard = held.lock();
            panic!("writer fails while it holds the lock");
        })
        .join();
        assert!(r.is_err());
        assert!(s.conn.is_poisoned());
        assert_eq!(select_one(&s), 1);
    }

    #[test]
    #[should_panic(expected = "store lock taken twice on one thread")]
    fn a_second_lock_on_one_thread_panics() {
        let s = Store::open_in_memory().unwrap();
        let _first = s.lock();
        let _second = s.lock();
    }

    #[test]
    fn two_threads_lock_in_turn() {
        let s = Arc::new(Store::open_in_memory().unwrap());
        let handles: Vec<_> = (0..4)
            .map(|_| {
                let s = s.clone();
                std::thread::spawn(move || (0..50).map(|_| select_one(&s)).sum::<i64>())
            })
            .collect();
        for h in handles {
            assert_eq!(h.join().unwrap(), 50);
        }
        // Each guard let go of its place: this thread locks again and again.
        assert_eq!(select_one(&s) + select_one(&s), 2);
    }

    #[test]
    fn two_stores_on_one_thread_pass() {
        let a = Store::open_in_memory().unwrap();
        let b = Store::open_in_memory().unwrap();
        let la = a.lock();
        let lb = b.lock();
        let one: i64 = la.query_row("SELECT 1", [], |r| r.get(0)).unwrap();
        let two: i64 = lb.query_row("SELECT 2", [], |r| r.get(0)).unwrap();
        assert_eq!((one, two), (1, 2));
        drop(la);
        drop(lb);
        assert_eq!(select_one(&a), 1);
    }

    #[test]
    fn downgrade_needs_the_lock() {
        let dir = std::env::temp_dir().join(format!(
            "workoutd-downgrade-{}-{}",
            std::process::id(),
            random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("workout.db");
        drop(Store::open(&path).unwrap());
        // A running server holds the lock: no second lock, so no downgrade.
        let server = ServerLock::take(&dir).unwrap();
        assert!(matches!(ServerLock::take(&dir), Err(LockError::Running)));
        drop(server);
        let lock = ServerLock::take(&dir).unwrap();
        downgrade(&path, SCHEMA_VERSION - 1, &lock).unwrap();
        let c = Connection::open(&path).unwrap();
        assert_eq!(schema_version(&c).unwrap(), SCHEMA_VERSION - 1);
        drop(c);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn db_id_is_made_once() {
        let s = Store::open_in_memory().unwrap();
        let first = s.db_id().unwrap();
        assert_eq!(first.len(), 32);
        assert_eq!(s.db_id().unwrap(), first);
        assert_eq!(meta_get(&s.lock(), "db_id").unwrap(), Some(first));
        let w = s.server_writer().unwrap();
        assert_eq!(s.server_writer().unwrap(), w);
        assert_ne!(w, s.db_id().unwrap());
    }
}
