mod common;
use common::temp_dir;
use workoutd::ids::{SEED_WRITER, is_id, seed_id};
use workoutd::slices::db::Store;
use workoutd::slices::db::StoreError;
use workoutd::slices::db::seams::{meta_get, schema_version, with_connection};

#[test]
fn fresh_database_is_migrated_with_wal() {
    let s = Store::open(&temp_dir().join("w.db")).unwrap();
    assert_eq!(schema_version(&s).unwrap(), 2);
    with_connection(&s, |c| {
        let jm: String = c
            .query_row("PRAGMA journal_mode", [], |r| r.get(0))
            .unwrap();
        assert_eq!(jm, "wal");
        let sy: i64 = c.query_row("PRAGMA synchronous", [], |r| r.get(0)).unwrap();
        assert_eq!(sy, 2);
        let fk: i64 = c
            .query_row("PRAGMA foreign_keys", [], |r| r.get(0))
            .unwrap();
        assert_eq!(fk, 1);
    });
}

#[test]
fn reopen_keeps_server_writer_and_version() {
    let p = temp_dir().join("w.db");
    let w1 = {
        let s = Store::open(&p).unwrap();
        s.server_writer().unwrap()
    };
    let s = Store::open(&p).unwrap();
    assert_eq!(s.server_writer().unwrap(), w1);
    assert!(is_id(&w1));
    assert_ne!(w1, SEED_WRITER);
    assert_eq!(schema_version(&s).unwrap(), 2);
}

#[test]
fn db_id_survives_a_restart() {
    let p = temp_dir().join("w.db");
    let first = {
        let s = Store::open(&p).unwrap();
        // Made by `open` itself, not by the first reader.
        let made = meta_get(&s, "db_id").unwrap().expect("made at open");
        assert_eq!(s.db_id().unwrap(), made);
        made
    };
    assert!(is_id(&first));
    let s = Store::open(&p).unwrap();
    assert_eq!(s.db_id().unwrap(), first);
}

#[test]
fn a_version_1_database_gains_the_pictures_table() {
    let p = temp_dir().join("w.db");
    rusqlite::Connection::open(&p)
        .unwrap()
        .execute_batch(concat!(
            include_str!("../migrations/0001_init.sql"),
            ";PRAGMA user_version = 1"
        ))
        .unwrap();
    let s = Store::open(&p).unwrap();
    assert_eq!(schema_version(&s).unwrap(), 2);
    let rows: i64 = with_connection(&s, |c| {
        c.query_row("SELECT count(*) FROM pictures", [], |r| r.get(0))
    })
    .unwrap();
    assert_eq!(rows, 0);
}

#[test]
fn newer_database_is_refused() {
    let p = temp_dir().join("w.db");
    {
        let s = Store::open(&p).unwrap();
        with_connection(&s, |c| c.execute_batch("PRAGMA user_version = 3")).unwrap();
    }
    assert!(matches!(Store::open(&p), Err(StoreError::Migration(_))));
}

#[test]
fn seed_id_rule() {
    assert_eq!(
        seed_id("exercise", "front-squats"),
        "3dc2b587efdd71d81810a42c910d4fd0"
    );
}
