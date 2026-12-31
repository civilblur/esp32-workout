//! The change log's guards on a server's store (query_only on, the log attached): `bookkeeping` may touch only the
//! bookkeeping tables and columns. Here and not in the db slice: the statements name other slices' tables (rule 3).

mod common;

use workoutd::slices::db::seams::{bookkeeping_now, logged_execute_now};
use workoutd::slices::db::{Store, StoreError};

const T0: i64 = 1_798_106_400_000;

fn denied(r: &Result<usize, StoreError>) -> bool {
    matches!(r, Err(StoreError::Sqlite(e))
        if e.sqlite_error_code() == Some(rusqlite::ErrorCode::AuthorizationForStatementDenied))
}

#[test]
fn bookkeeping_cannot_touch_records() {
    let dir = common::temp_dir();
    let s = Store::open_for_server(
        &dir.join("workout.db"),
        &dir.join("backup"),
        &dir.join("changes"),
        "2026-12-24",
    )
    .unwrap();
    let insert = "INSERT INTO devices (name, token_hash, created_at_ms) VALUES ('x', 'h', 1)";
    assert!(bookkeeping_now(&s, insert).is_err());
    // A device row through a logged write, so there is one to touch.
    logged_execute_now(&s, T0, insert).unwrap();
    let r = bookkeeping_now(&s, "UPDATE records SET hidden = 1");
    assert!(denied(&r), "{r:?}");
    bookkeeping_now(&s, "UPDATE devices SET last_seen_ms = 1").unwrap();
    assert!(bookkeeping_now(&s, "UPDATE devices SET name = 'y'").is_err());
    bookkeeping_now(&s, "DELETE FROM web_sessions").unwrap();
    // The change log's place is left out of the digest, but only db moves it.
    let r = bookkeeping_now(&s, "UPDATE change_log_state SET n = 999");
    assert!(denied(&r), "{r:?}");
}
