//! A credential for the slices' own unit tests: live until `end`.

use super::{Credential, Reader, StoreError, sealed};
use std::sync::atomic::{AtomicBool, Ordering};

pub struct TestWho(AtomicBool);

impl TestWho {
    pub fn live() -> TestWho {
        TestWho(AtomicBool::new(true))
    }
    pub fn ended() -> TestWho {
        TestWho(AtomicBool::new(false))
    }
    pub fn end(&self) {
        self.0.store(false, Ordering::SeqCst);
    }
}

impl sealed::Sealed for TestWho {}

impl Credential for TestWho {
    fn is_live(&self, _: &Reader<'_>, _: i64) -> Result<bool, StoreError> {
        Ok(self.0.load(Ordering::SeqCst))
    }
    fn id_scope(&self) -> String {
        "test:1".into()
    }
}

/// As if the server had opened a restored copy: the database takes a new id (written as `db` writes, under
/// `Writable`). Returns it.
pub fn new_db_id(store: &super::Store) -> String {
    let id = crate::ids::random_hex(16);
    let l = store.lock();
    let _w = super::Writable::on(&l).unwrap();
    l.execute("UPDATE meta SET value = ?1 WHERE key = 'db_id'", [&id])
        .expect("a new db_id");
    id
}

/// A file store with a new change log and `query_only` enforced, for the owners' change log tests.
pub fn logged_store(name: &str) -> std::sync::Arc<super::Store> {
    let dir = std::env::temp_dir().join(format!(
        "workoutd-owner-{name}-{}-{}",
        std::process::id(),
        crate::ids::random_hex(4)
    ));
    std::fs::create_dir_all(&dir).unwrap();
    std::sync::Arc::new(
        super::Store::open_enforcing_with_new_log(
            &dir.join("workout.db"),
            &dir.join("changes"),
            1_798_106_400_000,
        )
        .unwrap(),
    )
}

/// Every entry of the store's change log, in order.
pub fn logged(store: &super::Store) -> Vec<super::LoggedChange> {
    let dir = store.lock().log_dir().expect("a store with a change log");
    super::change_log::read_dir_entries(&dir).unwrap()
}

/// The last entry of `owner` and `kind`.
pub fn last_of(store: &super::Store, owner: super::Owner, kind: &str) -> super::LoggedChange {
    logged(store)
        .into_iter()
        .rev()
        .find(|e| e.owner == owner && e.kind == kind)
        .unwrap_or_else(|| panic!("no {owner:?}/{kind} entry"))
}

/// The reader of the store's current change log (voided entries left out by `after`).
pub fn log_reader(store: &super::Store) -> super::change_log::LogReader {
    let dir = store.lock().log_dir().expect("a store with a change log");
    let log_id: String = store
        .lock()
        .query_row("SELECT log_id FROM change_log_state", [], |r| r.get(0))
        .unwrap();
    super::change_log::LogReader::open_current(dir.parent().unwrap(), &log_id).unwrap()
}

/// Deletes the `server_writer` row of the database at `path` (a copy from before the writer existed).
pub fn remove_server_writer(path: &std::path::Path) {
    let s = super::Store::open(path).unwrap();
    let l = s.lock();
    let _w = super::Writable::on(&l).unwrap();
    l.execute("DELETE FROM meta WHERE key = 'server_writer'", [])
        .unwrap();
}
