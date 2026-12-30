//! The store kernel: the one SQLite connection behind one lock, its migrations and `meta`, its errors, the daily
//! backup and the sealed `Credential`.
//!
//! **Lock order, everywhere:** Home Assistant's `pending` login slot → the store (`Store::lock`) → one of {the stream
//! hub, the pairing code, Home Assistant's session-file lock}. Nothing takes the store while holding one of the last
//! three; nothing takes two of the last three at once. No lock is held across an `.await` (R29); a poisoned lock is
//! recovered. One thread never takes the store twice: `lock` panics instead of deadlocking.

pub mod backup;
pub mod change_log;
mod credential;
mod error;
pub mod files;
mod lock;
pub mod seams;
#[cfg(test)]
pub(in crate::slices) mod test_support;

pub use change_log::{Change, LoggedChange, Owner};
pub(in crate::slices) use credential::sealed;
pub use credential::{Credential, Reader};
pub use error::StoreError;
pub use lock::{LOCK_FILE, LockError, ServerLock};

use crate::clock::Clock;
use crate::ids::random_hex;
use change_log::ChangeLog;
use rusqlite::hooks::{AuthAction, AuthContext, Authorization};
use rusqlite::{Connection, OptionalExtension, Transaction};
use std::cell::RefCell;
use std::ops::{Deref, DerefMut};
use std::path::Path;
use std::sync::{Mutex, MutexGuard};

pub const SCHEMA_VERSION: i64 = 4;

/// Whether the connection is `PRAGMA query_only` outside the change log's helpers (`Locked::write`, `replay`,
/// `bookkeeping`) and the db slice's own init, migrations and copies (spec D9). On once every owner writes through
/// the helpers.
pub(in crate::slices) const ENFORCE_QUERY_ONLY: bool = true;

const MIGRATIONS: &[(i64, &str)] = &[
    (1, include_str!("../../../migrations/0001_init.sql")),
    (2, include_str!("../../../migrations/0002_pictures.sql")),
    (3, include_str!("../../../migrations/0003_mcp_tokens.sql")),
    (4, include_str!("../../../migrations/0004_change_log.sql")),
];

/// The way back from a version (to the one below it), each only removing what its migration added: the copy of the
/// SQL lives beside the migration, so no table name is in a Rust string (boundary rule 3).
const DOWNGRADES: &[(i64, &str)] = &[
    (
        3,
        include_str!("../../../migrations/0003_mcp_tokens.down.sql"),
    ),
    (
        4,
        include_str!("../../../migrations/0004_change_log.down.sql"),
    ),
];

thread_local! {
    /// The stores (their addresses) this thread holds the lock of.
    static HELD: RefCell<Vec<usize>> = const { RefCell::new(Vec::new()) };
}

pub struct Store {
    inner: Mutex<Inner>,
}

/// What the store's one mutex guards: the connection and the change log it appends to, so an append is under the
/// store lock by construction.
struct Inner {
    conn: Connection,
    log: Option<ChangeLog>,
    /// Set only by `open_for_restore`: the helpers that commit without appending (`commit_replayed`,
    /// `advance_to_log_end`, `void_uncommitted`) refuse on any other store, so no live path writes past the log.
    restore_build: bool,
    /// Set by `open_for_server`: a logged write with no log attached is refused, never committed unlogged.
    log_required: bool,
    #[cfg(test)]
    fail_next_commit: bool,
}

/// The locked connection. Not `Send`, so it cannot be held across an `.await` in a handler.
pub struct Locked<'a> {
    inner: MutexGuard<'a, Inner>,
    key: usize,
}

impl Deref for Locked<'_> {
    type Target = Connection;
    fn deref(&self) -> &Connection {
        &self.inner.conn
    }
}

impl DerefMut for Locked<'_> {
    fn deref_mut(&mut self) -> &mut Connection {
        &mut self.inner.conn
    }
}

/// The transaction a `Locked::write` or `Locked::replay` closure writes in.
pub struct WriteTx<'a> {
    tx: Transaction<'a>,
}

impl<'a> Deref for WriteTx<'a> {
    type Target = Transaction<'a>;
    fn deref(&self) -> &Transaction<'a> {
        &self.tx
    }
}

/// The connection inside `Locked::bookkeeping`: an authorizer allows writes only to the bookkeeping tables and
/// columns while it lives.
pub struct Bookkeeping<'a> {
    conn: &'a Connection,
}

impl Deref for Bookkeeping<'_> {
    type Target = Connection;
    fn deref(&self) -> &Connection {
        self.conn
    }
}

impl Drop for Bookkeeping<'_> {
    fn drop(&mut self) {
        self.conn
            .authorizer(None::<fn(AuthContext<'_>) -> Authorization>);
    }
}

/// Turns `query_only` off while it lives when it was on, and back on when dropped (also on a panic). Private to `db`
/// (and its modules).
struct Writable<'c> {
    conn: &'c Connection,
    was_on: bool,
}

impl<'c> Writable<'c> {
    fn on(conn: &'c Connection) -> Result<Writable<'c>, StoreError> {
        let was_on: bool = conn.query_row("PRAGMA query_only", [], |r| r.get(0))?;
        if was_on {
            conn.execute_batch("PRAGMA query_only = 0")?;
        }
        Ok(Writable { conn, was_on })
    }
}

impl Drop for Writable<'_> {
    fn drop(&mut self) {
        if self.was_on
            && let Err(e) = self.conn.execute_batch("PRAGMA query_only = 1")
        {
            // Fail closed: a connection left writable would let a write pass the change log. The database is
            // consistent (every commit is whole); the service manager starts the server again.
            eprintln!("store: cannot turn query_only back on ({e}): stopping");
            std::process::abort();
        }
    }
}

/// Armed after a change log append, disarmed by a successful commit: dropped armed (an error or a panic before the
/// commit), it marks the entries never committed and tries to write their `void` at once; until it is written every
/// logged write fails.
struct VoidOnDrop<'l> {
    log: &'l mut ChangeLog,
    range: Option<(i64, i64)>,
    now_ms: i64,
}

impl Drop for VoidOnDrop<'_> {
    fn drop(&mut self) {
        if let Some((first, last)) = self.range.take() {
            self.log.void_later(first, last);
            let _ = self.log.write_pending_void(self.now_ms);
        }
    }
}

/// `WORKOUTD_TEST_SLOW_COMMIT_MS` in a debug build: a wait between a change log append and its commit (the restore
/// drill's crash case). A release build never reads it.
#[cfg(debug_assertions)]
fn slow_commit_ms() -> Option<u64> {
    static MS: std::sync::OnceLock<Option<u64>> = std::sync::OnceLock::new();
    *MS.get_or_init(|| {
        std::env::var("WORKOUTD_TEST_SLOW_COMMIT_MS")
            .ok()
            .and_then(|v| v.parse().ok())
    })
}

/// The bookkeeping authorizer: reads and transactions pass; a write passes only on a bookkeeping table or column.
fn bookkeeping_only(ctx: AuthContext<'_>) -> Authorization {
    use backup::{BOOKKEEPING_COLUMNS, BOOKKEEPING_TABLES};
    let table_ok = |t: &str| BOOKKEEPING_TABLES.contains(&t);
    match ctx.action {
        AuthAction::Insert { table_name } | AuthAction::Delete { table_name } => {
            if table_ok(table_name) {
                Authorization::Allow
            } else {
                Authorization::Deny
            }
        }
        AuthAction::Update {
            table_name,
            column_name,
        } => {
            if table_ok(table_name) || BOOKKEEPING_COLUMNS.contains(&(table_name, column_name)) {
                Authorization::Allow
            } else {
                Authorization::Deny
            }
        }
        AuthAction::Read { .. }
        | AuthAction::Select
        | AuthAction::Function { .. }
        | AuthAction::Transaction { .. }
        | AuthAction::Savepoint { .. }
        | AuthAction::Recursive => Authorization::Allow,
        _ => Authorization::Deny,
    }
}

impl Locked<'_> {
    /// A committed change through the change log (spec "Writing"): `f` writes in one transaction and returns what it
    /// changed; when it changed rows it must name at least one change ("unlogged write" otherwise). The changes are
    /// appended and `fsync`ed before the commit, and `change_log_state.n` moves in the same transaction. A failed
    /// append rolls back; a failed commit leaves a pending `void`, and logged writes fail until it is written.
    pub(in crate::slices) fn write<T, E, F>(&mut self, now_ms: i64, f: F) -> Result<T, E>
    where
        E: From<StoreError>,
        F: FnOnce(&WriteTx<'_>) -> Result<(T, Vec<Change>), E>,
    {
        let inner: &mut Inner = &mut self.inner;
        let conn = &inner.conn;
        let _writable = Writable::on(conn)?;
        let tx = WriteTx {
            tx: conn.unchecked_transaction().map_err(StoreError::from)?,
        };
        let before = conn.total_changes();
        let (value, changes) = f(&tx)?;
        if changes.is_empty() {
            if conn.total_changes() != before {
                return Err(StoreError::Internal("unlogged write".into()).into());
            }
            tx.tx.commit().map_err(StoreError::from)?;
            return Ok(value);
        }
        let Some(log) = inner.log.as_mut() else {
            if inner.log_required {
                return Err(
                    StoreError::Internal("no change log attached: write refused".into()).into(),
                );
            }
            tx.tx.commit().map_err(StoreError::from)?;
            return Ok(value);
        };
        let numbers = log.append(now_ms, &changes)?;
        let (first, last) = match (numbers.first(), numbers.last()) {
            (Some(f), Some(l)) => (*f, *l),
            _ => return Err(StoreError::Internal("an append gave no number".into()).into()),
        };
        // From here the entries are in the log: anything short of a commit (an error or a panic) voids them.
        let mut unvoided = VoidOnDrop {
            log,
            range: Some((first, last)),
            now_ms,
        };
        #[cfg(test)]
        let forced = std::mem::take(&mut inner.fail_next_commit);
        #[cfg(not(test))]
        let forced = false;
        if forced {
            // Tests: the commit fails, and so does the `void` tried at once after it.
            #[cfg(test)]
            {
                unvoided.log.fail_next_appends = unvoided.log.fail_next_appends.max(1);
            }
        }
        // Debug builds only: the restore drill's crash case kills the server here, between the append and the commit.
        #[cfg(debug_assertions)]
        if let Some(ms) = slow_commit_ms() {
            std::thread::sleep(std::time::Duration::from_millis(ms));
        }
        let committed = (|| -> Result<(), StoreError> {
            let moved = tx.execute("UPDATE change_log_state SET n = ?1 WHERE id = 1", [last])?;
            if moved != 1 {
                return Err(StoreError::Internal(format!(
                    "change_log_state: {moved} rows moved, not 1"
                )));
            }
            if forced {
                return Err(StoreError::Internal("test: commit refused".into()));
            }
            tx.tx.commit()?;
            Ok(())
        })();
        match committed {
            Ok(()) => {
                unvoided.range = None;
                Ok(value)
            }
            // Dropping `unvoided` voids the entries (and tries to write the `void` at once).
            Err(e) => Err(e.into()),
        }
    }

    /// Refuses unless this store is a restore's build (`open_for_restore`).
    fn restore_build_only(&self) -> Result<(), StoreError> {
        if self.inner.restore_build {
            Ok(())
        } else {
            Err(StoreError::Internal("replay outside a restore".into()))
        }
    }

    /// Commits an entry already in the log (a restore's replay): `query_only` off, no unlogged-write guard, nothing
    /// appended, `change_log_state.n` set to `n` in the same transaction. Refused outside a restore's build.
    pub(in crate::slices) fn commit_replayed<E, F>(&mut self, n: i64, f: F) -> Result<(), E>
    where
        E: From<StoreError>,
        F: FnOnce(&WriteTx<'_>) -> Result<(), E>,
    {
        self.restore_build_only()?;
        let conn = &self.inner.conn;
        let _writable = Writable::on(conn)?;
        let tx = WriteTx {
            tx: conn.unchecked_transaction().map_err(StoreError::from)?,
        };
        f(&tx)?;
        tx.execute("UPDATE change_log_state SET n = ?1 WHERE id = 1", [n])
            .map_err(StoreError::from)?;
        tx.tx.commit().map_err(StoreError::from)?;
        Ok(())
    }

    /// Bookkeeping writes (never logged): only the backup digest's `BOOKKEEPING_TABLES` and `BOOKKEEPING_COLUMNS`,
    /// enforced by an SQLite authorizer installed for this call and removed after it.
    pub(in crate::slices) fn bookkeeping<T>(
        &mut self,
        f: impl FnOnce(&Bookkeeping<'_>) -> Result<T, StoreError>,
    ) -> Result<T, StoreError> {
        let conn = &self.inner.conn;
        let _writable = Writable::on(conn)?;
        conn.authorizer(Some(bookkeeping_only));
        let b = Bookkeeping { conn };
        f(&b)
    }

    /// Sets `change_log_state.n` to the attached log's last entry (after a replay that left out voided entries).
    pub(in crate::slices) fn advance_to_log_end(&mut self) -> Result<i64, StoreError> {
        self.restore_build_only()?;
        let Some(last) = self.inner.log.as_ref().map(|l| l.last_n()) else {
            return Err(StoreError::Internal("no change log attached".into()));
        };
        let _w = Writable::on(&self.inner.conn)?;
        self.inner
            .conn
            .execute("UPDATE change_log_state SET n = ?1 WHERE id = 1", [last])?;
        Ok(last)
    }

    /// Voids the entries `from..=to` of the attached log (never committed: a crash before a restore).
    pub(in crate::slices) fn void_uncommitted(
        &mut self,
        from: i64,
        to: i64,
        now_ms: i64,
    ) -> Result<(), StoreError> {
        self.restore_build_only()?;
        let log = self
            .inner
            .log
            .as_mut()
            .ok_or_else(|| StoreError::Internal("no change log attached".into()))?;
        log.void_later(from, to);
        log.write_pending_void(now_ms)
    }

    /// Appends a `log` entry of `kind` (`restored`) through `write`: the state row moves to it.
    pub(in crate::slices) fn log_event(
        &mut self,
        now_ms: i64,
        kind: &'static str,
        body: serde_json::Value,
    ) -> Result<i64, StoreError> {
        self.write(now_ms, |_| {
            let change = Change {
                owner: Owner::Log,
                kind,
                by: "restore".into(),
                body,
            };
            Ok::<_, StoreError>(((), vec![change]))
        })?;
        Ok(self.inner.log.as_ref().map_or(0, |l| l.last_n()))
    }

    /// `PRAGMA quick_check` is `ok`.
    pub(in crate::slices) fn quick_check(&self) -> Result<(), StoreError> {
        let check: String = self.query_row("PRAGMA quick_check", [], |r| r.get(0))?;
        if check == "ok" {
            Ok(())
        } else {
            Err(StoreError::Internal(format!("quick_check: {check}")))
        }
    }

    /// The folder of the attached change log.
    #[cfg(test)]
    pub(in crate::slices) fn log_dir(&self) -> Option<std::path::PathBuf> {
        self.inner.log.as_ref().map(|l| l.dir().to_path_buf())
    }

    #[cfg(test)]
    pub(in crate::slices) fn log_mut(&mut self) -> Option<&mut ChangeLog> {
        self.inner.log.as_mut()
    }

    /// Takes the change log away (a test of `log_required`).
    #[cfg(test)]
    pub(in crate::slices) fn detach_log_for_tests(&mut self) {
        self.inner.log = None;
    }

    /// Lets an owner's unit test replay on an ordinary store (only a restore's build may otherwise).
    #[cfg(test)]
    pub(in crate::slices) fn allow_replay_for_tests(&mut self) {
        self.inner.restore_build = true;
    }

    #[cfg(test)]
    pub(in crate::slices) fn fail_next_commit_for_tests(&mut self) {
        self.inner.fail_next_commit = true;
    }

    /// The `void` tried right after the next failed logged write fails too.
    #[cfg(test)]
    pub(in crate::slices) fn fail_next_commit_for_tests_void_only(&mut self) {
        if let Some(log) = self.inner.log.as_mut() {
            log.fail_void_once = true;
        }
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
        Store::init(Connection::open(path)?, ENFORCE_QUERY_ONLY)
    }

    pub fn open_in_memory() -> Result<Store, StoreError> {
        Store::init(Connection::open_in_memory()?, ENFORCE_QUERY_ONLY)
    }

    /// A store on `path` with `query_only` enforced and a new change log in `changes_dir` (the guard tests).
    #[cfg(test)]
    pub(in crate::slices) fn open_enforcing_with_new_log(
        path: &Path,
        changes_dir: &Path,
        now_ms: i64,
    ) -> Result<Store, StoreError> {
        let s = Store::init(Connection::open(path)?, true)?;
        s.start_log(changes_dir, None, "new database", now_ms)?;
        Ok(s)
    }

    /// An in-memory store with `query_only` enforced and no log.
    #[cfg(test)]
    pub(in crate::slices) fn enforcing_for_tests() -> Result<Store, StoreError> {
        Store::init(Connection::open_in_memory()?, true)
    }

    /// `enforcing_for_tests` on which an owner's unit test may replay (as on a restore's build).
    #[cfg(test)]
    pub(in crate::slices) fn replaying_for_tests() -> Result<Store, StoreError> {
        let s = Store::enforcing_for_tests()?;
        s.lock().allow_replay_for_tests();
        Ok(s)
    }

    /// Starts a new change log for this database: its folder, entry 1 `log/started`, and the `change_log_state` row.
    pub(in crate::slices) fn start_log(
        &self,
        changes_dir: &Path,
        covers_copy: Option<&str>,
        reason: &str,
        now_ms: i64,
    ) -> Result<(), StoreError> {
        let mut l = self.lock();
        let writer = server_writer_in(&l)?;
        let log = ChangeLog::start_new(changes_dir, &writer, covers_copy, reason, now_ms)?;
        {
            let _w = Writable::on(&l)?;
            l.execute(
                "INSERT INTO change_log_state (id, log_id, n) VALUES (1, ?1, ?2) \
                 ON CONFLICT(id) DO UPDATE SET log_id = excluded.log_id, n = excluded.n",
                rusqlite::params![log.log_id(), log.last_n()],
            )?;
        }
        l.inner.log = Some(log);
        Ok(())
    }

    /// `open` for the server: before the first migration of a database that already has a schema
    /// (`0 < user_version < SCHEMA_VERSION`), a whole copy goes to `<backup_dir>/workout-pre-v<SCHEMA_VERSION>-<day>.db`
    /// (0600, through a `.tmp` and a rename as the daily backup, so a second upgrade on one day replaces it). That
    /// name is not a daily backup's: `prune` never removes it and the daily skip never compares against it.
    ///
    /// Then the change log in `changes_dir` (spec "Starting"): a new one when the database names none (its entry 1
    /// says which copy it covers from 0: the copy just made before the migration), the named one when it holds every
    /// committed entry (entries above the database's place were never committed: they get a `void`), else a new one.
    pub fn open_for_server(
        path: &Path,
        backup_dir: &Path,
        changes_dir: &Path,
        day: &str,
    ) -> Result<Store, StoreError> {
        let conn = Connection::open(path)?;
        let current = schema_version(&conn)?;
        let mut covers_copy = None;
        if 0 < current && current < SCHEMA_VERSION {
            let name = format!("workout-pre-v{SCHEMA_VERSION}-{day}.db");
            let copy = backup::copy_named(&conn, backup_dir, &name)?;
            eprintln!(
                "database is version {current}: copied to {} before the migration to {SCHEMA_VERSION}",
                copy.display()
            );
            covers_copy = Some(name);
        }
        let store = Store::init(conn, ENFORCE_QUERY_ONLY)?;
        let now_ms = crate::clock::SystemClock.now_ms();
        store.attach_log_at_start(changes_dir, covers_copy.as_deref(), now_ms)?;
        store.lock().inner.log_required = true;
        Ok(store)
    }

    /// The start check of the change log (spec "Starting").
    fn attach_log_at_start(
        &self,
        changes_dir: &Path,
        covers_copy: Option<&str>,
        now_ms: i64,
    ) -> Result<(), StoreError> {
        change_log::remove_interrupted_starts(changes_dir);
        let state: Option<(String, i64)> = self
            .lock()
            .query_row(
                "SELECT log_id, n FROM change_log_state WHERE id = 1",
                [],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .optional()?;
        let Some((log_id, n)) = state else {
            let reason = if covers_copy.is_some() {
                "upgrade"
            } else {
                "new database"
            };
            return self.start_log(changes_dir, covers_copy, reason, now_ms);
        };
        let dir = changes_dir.join(&log_id);
        if !dir.is_dir() {
            eprintln!(
                "change log {log_id} is missing but the database is at {n}: a new change log starts; older copies restore as they were"
            );
            return self.start_log(changes_dir, None, "log behind the database", now_ms);
        }
        // A tail that cannot be cut now is cut by the next append (`write_lines`); the reader skips it meanwhile.
        if let Err(e) = change_log::cut_torn_tail(&dir) {
            eprintln!(
                "change log {log_id}: its newest file cannot be cut back ({e}); the next write cuts it"
            );
        }
        let reader = match change_log::LogReader::open_dir(&dir, &log_id) {
            Ok(reader) => reader,
            Err(e) => {
                eprintln!("{e}: a new change log starts; older copies restore as they were");
                return self.start_log(changes_dir, None, "log damaged", now_ms);
            }
        };
        if reader.last_n() < n {
            eprintln!(
                "change log {log_id} ends at {} but the database is at {n}: a new change log starts; older copies restore as they were",
                reader.last_n()
            );
            return self.start_log(changes_dir, None, "log behind the database", now_ms);
        }
        let mut log = ChangeLog::from_reader(&reader);
        let mut l = self.lock();
        if reader.last_n() > n {
            // Written ahead, never committed.
            log.void_later(n + 1, reader.last_n());
            match log.write_pending_void(now_ms) {
                Ok(()) => {
                    let _w = Writable::on(&l)?;
                    l.execute(
                        "UPDATE change_log_state SET n = ?1 WHERE id = 1",
                        [log.last_n()],
                    )?;
                }
                // A full disk, say: the server starts with the void pending, the state row stays at `n`; reads and
                // pulls work, and every logged write writes the void first (and fails until it can).
                Err(e) => eprintln!(
                    "change log {log_id}: entries {} to {} were never committed and their void cannot be written \
                     yet ({e}); writes fail until it can",
                    n + 1,
                    reader.last_n()
                ),
            }
        }
        l.inner.log = Some(log);
        Ok(())
    }

    /// Opens a restored copy beside the live database for a restore's replay (spec "Restore" step 3): migrations run
    /// with no copy before them; `server_writer` is set from the log when the copy has none; `synchronous = OFF` (a
    /// scratch file, `fsync`ed once before the swap), set after `init`; `log`, when given, is attached without the
    /// start check, so the entries after the copy are replayed, not voided.
    pub(in crate::slices) fn open_for_restore(
        path: &Path,
        log: Option<&change_log::LogReader>,
        server_writer: &str,
    ) -> Result<Store, StoreError> {
        let conn = Connection::open(path)?;
        let had_writer = conn
            .query_row(
                "SELECT value FROM meta WHERE key = 'server_writer'",
                [],
                |r| r.get::<_, String>(0),
            )
            .optional()
            .unwrap_or(None)
            .is_some();
        let store = Store::init(conn, ENFORCE_QUERY_ONLY)?;
        {
            let mut l = store.lock();
            {
                let _w = Writable::on(&l)?;
                // A pruned log has lost its `started` entry: the writer `init` made stays.
                if !had_writer && !server_writer.is_empty() {
                    meta_set(&l, "server_writer", server_writer)?;
                }
                l.execute_batch("PRAGMA synchronous = OFF")?;
            }
            l.inner.log = log.map(ChangeLog::from_reader);
            l.inner.restore_build = true;
        }
        Ok(store)
    }

    fn init(mut conn: Connection, enforce: bool) -> Result<Store, StoreError> {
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
        // Made here when absent (a new database, or a restored backup copy, which holds no `db_id`), never later: the
        // accessors only read, so no write path changes a `meta` row behind the change log.
        if meta_get(&conn, "db_id")?.is_none() {
            meta_set(&conn, "db_id", &random_hex(16))?;
        }
        if meta_get(&conn, "server_writer")?.is_none() {
            meta_set(&conn, "server_writer", &random_hex(16))?;
        }
        if enforce {
            conn.execute_batch("PRAGMA query_only = 1")?;
        }
        Ok(Store {
            inner: Mutex::new(Inner {
                conn,
                log: None,
                restore_build: false,
                log_required: false,
                #[cfg(test)]
                fail_next_commit: false,
            }),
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
        let inner = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        HELD.with(|held| held.borrow_mut().push(key));
        Locked { inner, key }
    }

    /// The database's random id, sent in the sync replies: a device that meets another one syncs again from the start.
    pub fn db_id(&self) -> Result<String, StoreError> {
        db_id_in(&self.lock())
    }

    /// The server's own writer id, made once.
    pub fn server_writer(&self) -> Result<String, StoreError> {
        server_writer_in(&self.lock())
    }

    /// The id of the change log this store appends to; `None` when it has none (a test store).
    pub fn log_id(&self) -> Option<String> {
        self.inner
            .lock()
            .unwrap_or_else(|e| e.into_inner())
            .log
            .as_ref()
            .map(|l| l.log_id().to_string())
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

/// `Store::server_writer` on a connection already locked. Made at open; only read here.
pub(in crate::slices) fn server_writer_in(c: &Connection) -> Result<String, StoreError> {
    meta_get(c, "server_writer")?
        .ok_or_else(|| StoreError::Internal("the database has no server writer".into()))
}

/// `Store::db_id` on a connection already locked. Made at open; only read here.
pub(in crate::slices) fn db_id_in(c: &Connection) -> Result<String, StoreError> {
    meta_get(c, "db_id")?.ok_or_else(|| StoreError::Internal("the database has no db_id".into()))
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
        assert!(s.inner.is_poisoned());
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
    fn the_store_runs_with_synchronous_full() {
        // The change log's crash reasoning depends on it (spec D8).
        let dir = std::env::temp_dir().join(format!(
            "workoutd-sync-{}-{}",
            std::process::id(),
            random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        let sync = |s: &Store| -> i64 {
            s.lock()
                .query_row("PRAGMA synchronous", [], |r| r.get(0))
                .unwrap()
        };
        assert_eq!(sync(&Store::open(&dir.join("a.db")).unwrap()), 2);
        let s = Store::open_for_server(
            &dir.join("b.db"),
            &dir.join("backup"),
            &dir.join("changes"),
            "2026-12-30",
        )
        .unwrap();
        assert_eq!(sync(&s), 2);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn db_id_and_writer_are_made_at_open() {
        let s = Store::enforcing_for_tests().unwrap();
        let l = s.lock();
        assert!(meta_get(&l, "db_id").unwrap().is_some());
        assert!(meta_get(&l, "server_writer").unwrap().is_some());
        let before = l.total_changes();
        db_id_in(&l).unwrap();
        server_writer_in(&l).unwrap();
        assert_eq!(l.total_changes(), before, "reading them changes no row");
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
