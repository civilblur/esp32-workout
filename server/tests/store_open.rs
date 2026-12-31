mod common;
use common::{T0, W_DEV, rec, records_of, temp_dir};
use std::path::Path;
use std::sync::Arc;
use workoutd::ids::{SEED_WRITER, is_id, seed_id};
use workoutd::slices::db::StoreError;
use workoutd::slices::db::seams::{meta_get, schema_version, with_connection};
use workoutd::slices::db::{SCHEMA_VERSION, ServerLock, Store, downgrade};

#[test]
fn fresh_database_is_migrated_with_wal() {
    let s = Store::open(&temp_dir().join("w.db")).unwrap();
    assert_eq!(schema_version(&s).unwrap(), SCHEMA_VERSION);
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
    assert_eq!(schema_version(&s).unwrap(), SCHEMA_VERSION);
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
    assert_eq!(schema_version(&s).unwrap(), SCHEMA_VERSION);
    let rows: i64 = with_connection(&s, |c| {
        c.query_row("SELECT count(*) FROM pictures", [], |r| r.get(0))
    })
    .unwrap();
    assert_eq!(rows, 0);
}

#[test]
fn a_newer_database_is_refused() {
    // The same check makes a version-3 server refuse a version-4 database: a server that does not write the change
    // log cannot write into a logged database unnoticed.
    let p = temp_dir().join("w.db");
    {
        let s = Store::open(&p).unwrap();
        with_connection(&s, |c| c.execute_batch("PRAGMA user_version = 5")).unwrap();
    }
    match Store::open(&p) {
        Err(StoreError::Migration(m)) => {
            assert_eq!(m, "database is version 5, this server knows up to 4")
        }
        Err(e) => panic!("expected a migration error, got {e}"),
        Ok(_) => panic!("expected a migration error, got a store"),
    }
}

#[test]
fn seed_id_rule() {
    assert_eq!(
        seed_id("exercise", "front-squats"),
        "3dc2b587efdd71d81810a42c910d4fd0"
    );
}

/// A database at version 2 (before the MCP tokens), as a server of plan 1 left it, with one set.
fn version_2_file(p: &Path) {
    let c = rusqlite::Connection::open(p).unwrap();
    c.execute_batch(concat!(
        include_str!("../migrations/0001_init.sql"),
        ";",
        include_str!("../migrations/0002_pictures.sql"),
        ";PRAGMA user_version = 2"
    ))
    .unwrap();
    c.execute(
        "INSERT INTO records (id, kind, changed_at_ms, approx, writer, seq, hidden, data, change_no, received_at_ms) \
         VALUES ('a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1', 'set', 1, 0, ?1, 1, 0, '{\"reps\":5}', 1, 1)",
        [W_DEV],
    )
    .unwrap();
}

/// A database at version 3 (MCP tokens, no change log), as the server before the change log left it.
fn version_3_file(p: &Path) {
    version_2_file(p);
    rusqlite::Connection::open(p)
        .unwrap()
        .execute_batch(concat!(
            include_str!("../migrations/0003_mcp_tokens.sql"),
            ";PRAGMA user_version = 3"
        ))
        .unwrap();
}

fn file_version(p: &Path) -> i64 {
    rusqlite::Connection::open(p)
        .unwrap()
        .query_row("PRAGMA user_version", [], |r| r.get(0))
        .unwrap()
}

/// Every table of `c` but those in `skip` (comma separated), each with its rows as text, in rowid order.
fn dump(c: &rusqlite::Connection, skip: &str) -> Vec<(String, Vec<Vec<String>>)> {
    let skip: Vec<&str> = skip.split(',').collect();
    let tables: Vec<String> = c
        .prepare("SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%' ORDER BY name")
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .map(|t| t.unwrap())
        .filter(|t: &String| !skip.contains(&t.as_str()))
        .collect();
    tables
        .into_iter()
        .map(|t| {
            let mut st = c
                .prepare(&format!("SELECT * FROM \"{t}\" ORDER BY rowid"))
                .unwrap();
            let n = st.column_count();
            let rows = st
                .query_map([], |r| {
                    Ok((0..n)
                        .map(|i| format!("{:?}", r.get_ref(i).unwrap()))
                        .collect::<Vec<_>>())
                })
                .unwrap()
                .map(|r| r.unwrap())
                .collect();
            (t, rows)
        })
        .collect()
}

fn has_table(c: &rusqlite::Connection, name: &str) -> bool {
    c.query_row(
        "SELECT count(*) FROM sqlite_schema WHERE type = 'table' AND name = ?1",
        [name],
        |r| r.get::<_, i64>(0),
    )
    .unwrap()
        > 0
}

#[test]
fn a_version_2_database_opens_as_4() {
    let dir = temp_dir();
    let p = dir.join("w.db");
    version_2_file(&p);
    let s = Store::open(&p).unwrap();
    assert_eq!(schema_version(&s).unwrap(), 4);
    with_connection(&s, |c| {
        assert!(has_table(c, "mcp_tokens"));
        assert!(has_table(c, "change_log_state"));
        let sets: i64 = c
            .query_row("SELECT count(*) FROM records", [], |r| r.get(0))
            .unwrap();
        assert_eq!(sets, 1);
    });
}

#[test]
fn a_version_3_database_opens_as_4_with_a_copy_before() {
    let dir = temp_dir();
    let p = dir.join("workout.db");
    let backups = dir.join("backup");
    version_3_file(&p);
    let s = Store::open_for_server(&p, &backups, &dir.join("changes"), "2026-12-30").unwrap();
    assert_eq!(schema_version(&s).unwrap(), 4);
    let copy = backups.join("workout-pre-v4-2026-12-30.db");
    assert_eq!(file_version(&copy), 3);
    assert!(has_table(
        &rusqlite::Connection::open(&copy).unwrap(),
        "mcp_tokens"
    ));
}

#[test]
fn downgrade_from_4_to_2_keeps_every_record() {
    let p = temp_dir().join("w.db");
    {
        let s = Arc::new(Store::open(&p).unwrap());
        let r = rec(
            "set",
            "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1",
            T0,
            W_DEV,
            1,
            serde_json::json!({"reps": 5}),
        );
        workoutd::slices::records::seams::apply_versions(&records_of(&s), &[r]).unwrap();
        with_connection(&s, |c| {
            c.execute_batch(
                "INSERT INTO accounts (username, password_hash, created_at_ms) VALUES ('owner', 'phc', 1); \
                 INSERT INTO devices (name, token_hash, created_at_ms) VALUES ('board', 'dev-hash', 1); \
                 INSERT INTO mcp_tokens (name, account_id, account_stamp, token_hash, created_at_ms) \
                 VALUES ('Claude', 1, 'stamp', 'mcp-hash', 1);",
            )
        })
        .unwrap();
    }
    let before = dump(
        &rusqlite::Connection::open(&p).unwrap(),
        "mcp_tokens,change_log_state",
    );
    assert!(
        before
            .iter()
            .any(|(t, rows)| t == "records" && rows.len() == 1)
    );
    downgrade(&p, 2, &lock_of(&p)).unwrap();
    let c = rusqlite::Connection::open(&p).unwrap();
    assert_eq!(file_version(&p), 2);
    assert!(!has_table(&c, "mcp_tokens"));
    assert!(!has_table(&c, "change_log_state"));
    assert_eq!(dump(&c, "mcp_tokens,change_log_state"), before);
    drop(c);
    // A plan 1 server opens it (it knows up to 2); this one upgrades it again.
    assert_eq!(schema_version(&Store::open(&p).unwrap()).unwrap(), 4);
}

#[test]
fn downgrade_refuses_other_versions() {
    let dir = temp_dir();
    let v2 = dir.join("v2.db");
    version_2_file(&v2);
    let before = dump(&rusqlite::Connection::open(&v2).unwrap(), "");
    assert!(matches!(
        downgrade(&v2, 2, &lock_of(&v2)),
        Err(StoreError::Migration(_))
    ));
    assert!(matches!(
        downgrade(&v2, 1, &lock_of(&v2)),
        Err(StoreError::Migration(_))
    ));
    assert_eq!(file_version(&v2), 2);
    assert_eq!(dump(&rusqlite::Connection::open(&v2).unwrap(), ""), before);

    let v4 = dir.join("v4.db");
    drop(Store::open(&v4).unwrap());
    for to in [1, 0, 4, 5] {
        assert!(
            matches!(
                downgrade(&v4, to, &lock_of(&v4)),
                Err(StoreError::Migration(_))
            ),
            "to {to}"
        );
    }
    assert_eq!(file_version(&v4), 4);
    assert!(has_table(
        &rusqlite::Connection::open(&v4).unwrap(),
        "change_log_state"
    ));
    // No database there: nothing is made.
    let none = dir.join("none.db");
    assert!(downgrade(&none, 2, &lock_of(&none)).is_err());
    assert!(!none.exists());
}

#[test]
fn a_migration_is_preceded_by_a_copy() {
    let dir = temp_dir();
    let p = dir.join("workout.db");
    let backups = dir.join("backup");
    version_2_file(&p);
    let before = dump(&rusqlite::Connection::open(&p).unwrap(), "");
    let s = Store::open_for_server(&p, &backups, &dir.join("changes"), "2026-12-29").unwrap();
    assert_eq!(schema_version(&s).unwrap(), 4);
    let copy = backups.join("workout-pre-v4-2026-12-29.db");
    assert!(copy.exists());
    assert_eq!(file_version(&copy), 2);
    // The same records; the copy has no db_id (as every backup), so a restore of it makes a new one.
    let strip = |d: Vec<(String, Vec<Vec<String>>)>| {
        d.into_iter()
            .filter(|(t, _)| t != "meta")
            .collect::<Vec<_>>()
    };
    assert_eq!(
        strip(dump(&rusqlite::Connection::open(&copy).unwrap(), "")),
        strip(before)
    );
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        assert_eq!(
            std::fs::metadata(&copy).unwrap().permissions().mode() & 0o777,
            0o600
        );
    }
    let names: Vec<String> = std::fs::read_dir(&backups)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .collect();
    assert_eq!(names, ["workout-pre-v4-2026-12-29.db"]);
    // The daily prune never removes it.
    assert_eq!(workoutd::slices::db::backup::prune(&backups, 0).unwrap(), 0);
    assert!(copy.exists());
    drop(s);
    // Opened again at version 4: no new copy.
    drop(Store::open_for_server(&p, &backups, &dir.join("changes"), "2026-12-30").unwrap());
    assert!(!backups.join("workout-pre-v4-2026-12-30.db").exists());

    // A new, empty database makes no copy.
    let fresh = temp_dir();
    drop(
        Store::open_for_server(
            &fresh.join("workout.db"),
            &fresh.join("backup"),
            &fresh.join("changes"),
            "2026-12-29",
        )
        .unwrap(),
    );
    assert!(
        !fresh
            .join("backup")
            .join("workout-pre-v4-2026-12-29.db")
            .exists()
    );
}

#[test]
fn a_second_upgrade_on_one_day_replaces_the_copy() {
    let dir = temp_dir();
    let p = dir.join("workout.db");
    let backups = dir.join("backup");
    version_2_file(&p);
    drop(Store::open_for_server(&p, &backups, &dir.join("changes"), "2026-12-29").unwrap());
    downgrade(&p, 2, &lock_of(&p)).unwrap();
    // A stale `.tmp` from a crash is no obstacle either.
    std::fs::write(backups.join("workout-pre-v4-2026-12-29.db.tmp"), b"junk").unwrap();
    let s = Store::open_for_server(&p, &backups, &dir.join("changes"), "2026-12-29").unwrap();
    assert_eq!(schema_version(&s).unwrap(), 4);
    let names: Vec<String> = std::fs::read_dir(&backups)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .collect();
    assert_eq!(names, ["workout-pre-v4-2026-12-29.db"]);
    assert_eq!(
        file_version(&backups.join("workout-pre-v4-2026-12-29.db")),
        2
    );
}

/// The server lock of the folder `db` is in (a fresh one each call: taken and let go at once after the call).
fn lock_of(db: &Path) -> ServerLock {
    ServerLock::take(db.parent().unwrap()).unwrap()
}
