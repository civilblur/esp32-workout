mod common;

use common::*;
use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::Arc;
use workoutd::config::Config;
use workoutd::slices::db::Store;
use workoutd::slices::db::backup::{Backup, backup_if_changed, backup_once, private_files, prune};
use workoutd::slices::db::seams::with_connection;
use workoutd::slices::pictures::{Pictures, seams as pictures};
use workoutd::slices::records::seams::{apply_versions, seed_records};

fn config(vars: &[(&str, &str)]) -> Result<Config, String> {
    let m: HashMap<&str, &str> = vars.iter().copied().collect();
    Config::from_vars(|k| m.get(k).map(|v| v.to_string()))
}

#[test]
fn config_defaults_and_overrides() {
    let c = config(&[]).unwrap();
    assert_eq!(c.data_dir, PathBuf::from("/data"));
    assert_eq!(c.listen.to_string(), "0.0.0.0:8787");
    assert_eq!(c.db_path(), PathBuf::from("/data/workout.db"));
    assert_eq!(c.backup_dir(), PathBuf::from("/data/backup"));

    let c = config(&[
        ("WORKOUT_DATA_DIR", "/tmp/w"),
        ("WORKOUT_LISTEN", "127.0.0.1:9000"),
    ])
    .unwrap();
    assert_eq!(c.db_path(), PathBuf::from("/tmp/w/workout.db"));
    assert_eq!(c.listen.to_string(), "127.0.0.1:9000");

    assert!(config(&[("WORKOUT_LISTEN", "nonsense")]).is_err());
}

#[test]
fn backup_is_a_readable_copy() {
    let dir = temp_dir();
    let backups = dir.join("backup"); // not there yet: backup_once makes it
    let store = Arc::new(Store::open(&dir.join("workout.db")).unwrap());
    records_of(&store).apply_seed().unwrap();

    let path = backup_once(&store, &backups, "2026-12-24").unwrap();
    assert_eq!(path, backups.join("workout-2026-12-24.db"));
    let copy = Arc::new(Store::open(&path).unwrap());
    assert_eq!(records_of(&copy).count().unwrap(), 23);
    drop(copy);

    let mut hidden = seed_records().remove(0);
    hidden.hidden = true;
    hidden.changed_at_ms = T0;
    hidden.writer = W_DEV.to_string();
    apply_versions(&records_of(&store), std::slice::from_ref(&hidden)).unwrap();
    std::fs::write(backups.join("workout-2026-12-24.db.tmp"), b"stale").unwrap();

    backup_once(&store, &backups, "2026-12-24").unwrap();
    let copy = Arc::new(Store::open(&path).unwrap());
    assert!(
        records_of(&copy)
            .get(&hidden.id)
            .unwrap()
            .unwrap()
            .record
            .hidden
    );
    drop(copy);
    assert!(
        std::fs::read_dir(&backups).unwrap().all(|e| !e
            .unwrap()
            .file_name()
            .to_string_lossy()
            .ends_with(".tmp"))
    );
}

#[test]
fn backup_carries_pictures() {
    let dir = temp_dir();
    let store = Arc::new(Store::open(&dir.join("workout.db")).unwrap());
    let bytes = [0xFF, 0xD8, 0xFF, 0xD9];
    let (id, _) = pictures::put_now(&pictures_of(&store), &bytes).unwrap();

    let path = backup_once(&store, &dir.join("backup"), "2026-12-24").unwrap();
    let copy = Arc::new(Store::open(&path).unwrap());
    assert_eq!(
        pictures_of(&copy).read(&id).unwrap().as_deref(),
        Some(&bytes[..])
    );
}

#[test]
fn restored_copy_gets_a_new_db_id_each_time() {
    let dir = temp_dir();
    let backups = dir.join("backup");
    let store = Store::open(&dir.join("workout.db")).unwrap();
    let live = store.db_id().unwrap();

    let path = backup_once(&store, &backups, "2026-12-24").unwrap();
    // Nothing but the copy: no `-wal` or `-journal` stays beside it.
    let names: Vec<_> = std::fs::read_dir(&backups)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .collect();
    assert_eq!(names, ["workout-2026-12-24.db"]);
    let rows: i64 = rusqlite::Connection::open(&path)
        .unwrap()
        .query_row("SELECT count(*) FROM meta WHERE key = 'db_id'", [], |r| {
            r.get(0)
        })
        .unwrap();
    assert_eq!(rows, 0);

    // Two restores of one copy.
    let restored: Vec<String> = ["first.db", "second.db"]
        .iter()
        .map(|name| {
            let to = dir.join(name);
            std::fs::copy(&path, &to).unwrap();
            let s = Store::open(&to).unwrap();
            let id = s.db_id().unwrap();
            assert!(workoutd::ids::is_id(&id));
            id
        })
        .collect();
    assert_ne!(restored[0], restored[1]);
    assert!(!restored.contains(&live));
    assert_eq!(store.db_id().unwrap(), live);
}

#[test]
fn prune_keeps_the_newest_seven() {
    let dir = temp_dir();
    let others = [
        "notes.txt",
        "workout-2026-12-01.db-wal",
        "workout-2026-12-02.db.tmp",
    ];
    for day in 16..=24 {
        std::fs::write(dir.join(format!("workout-2026-12-{day}.db")), b"x").unwrap();
    }
    for name in others {
        std::fs::write(dir.join(name), b"x").unwrap();
    }

    assert_eq!(prune(&dir, 7).unwrap(), 2);

    assert!(!dir.join("workout-2026-12-16.db").exists());
    assert!(!dir.join("workout-2026-12-17.db").exists());
    for day in 18..=24 {
        assert!(dir.join(format!("workout-2026-12-{day}.db")).exists());
    }
    for name in others {
        assert!(dir.join(name).exists(), "{name}");
    }
}

#[cfg(unix)]
#[test]
fn backups_are_private() {
    use std::os::unix::fs::PermissionsExt;
    let mode = |p: &std::path::Path| std::fs::metadata(p).unwrap().permissions().mode() & 0o777;
    let dir = temp_dir();
    let store = Store::open(&dir.join("workout.db")).unwrap();

    let new = dir.join("new");
    let path = backup_once(&store, &new, "2026-12-24").unwrap();
    assert_eq!((mode(&new), mode(&path)), (0o700, 0o600));

    // A directory that is already there and open to others is tightened.
    let old = dir.join("old");
    std::fs::create_dir(&old).unwrap();
    std::fs::set_permissions(&old, std::fs::Permissions::from_mode(0o755)).unwrap();
    let path = backup_once(&store, &old, "2026-12-24").unwrap();
    assert_eq!((mode(&old), mode(&path)), (0o700, 0o600));
}

#[cfg(unix)]
#[test]
fn start_up_tightens_existing_files() {
    use std::io::BufRead;
    use std::os::unix::fs::PermissionsExt;
    use std::process::{Command, Stdio};
    let mode = |p: &std::path::Path| std::fs::metadata(p).unwrap().permissions().mode() & 0o777;
    let dir = temp_dir();
    let db = dir.join("workout.db");
    drop(Store::open(&db).unwrap());
    let backups = dir.join("backup");
    std::fs::create_dir(&backups).unwrap();
    let old = backups.join("workout-2026-12-01.db");
    std::fs::write(&old, b"x").unwrap();
    for p in [&db, &old] {
        std::fs::set_permissions(p, std::fs::Permissions::from_mode(0o644)).unwrap();
    }

    let mut server = Command::new(env!("CARGO_BIN_EXE_workoutd"))
        .env("WORKOUT_DATA_DIR", &dir)
        .env("WORKOUT_LISTEN", "127.0.0.1:0")
        .env("WORKOUTD_SETUP_TOKEN", "throwaway-test-token")
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    let listening = std::io::BufReader::new(server.stderr.take().unwrap())
        .lines()
        .map_while(Result::ok)
        .any(|line| line.contains("listening on"));
    let modes = (mode(&db), mode(&old));
    server.kill().unwrap();
    server.wait().unwrap();

    assert!(listening);
    assert_eq!(modes, (0o600, 0o600));
}

#[cfg(unix)]
#[test]
fn a_symlink_named_like_a_backup_is_skipped() {
    use std::os::unix::fs::PermissionsExt;
    let mode = |p: &std::path::Path| std::fs::metadata(p).unwrap().permissions().mode() & 0o777;
    let dir = temp_dir();
    let backups = dir.join("backup");
    std::fs::create_dir(&backups).unwrap();
    let outside = dir.join("someone-elses-file");
    let other = backups.join("workout-notes"); // not a name the server makes
    for p in [&outside, &other] {
        std::fs::write(p, b"x").unwrap();
        std::fs::set_permissions(p, std::fs::Permissions::from_mode(0o644)).unwrap();
    }
    std::os::unix::fs::symlink(&outside, backups.join("workout-2026-12-02.db")).unwrap();

    private_files(&dir.join("workout.db"), &backups, &dir.join("changes")).unwrap();

    assert_eq!((mode(&outside), mode(&other)), (0o644, 0o644));
}

/// The backup names in `dir`, oldest first.
fn backup_names(dir: &std::path::Path) -> Vec<String> {
    let mut names: Vec<String> = std::fs::read_dir(dir)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .filter(|n| n.starts_with("workout-") && n.ends_with(".db"))
        .collect();
    names.sort();
    names
}

/// The account and session rows the bookkeeping tests need, on a store with no accounts owner: what
/// `slices::accounts`' store writes.
mod accounts {
    use rusqlite::{Connection, OptionalExtension, params};

    pub fn create(c: &Connection, username: &str, phc: &str, at: i64) -> Option<i64> {
        let n = c
            .execute(
                "INSERT OR IGNORE INTO accounts (username, password_hash, created_at_ms) VALUES (?1, ?2, ?3)",
                params![username, phc, at],
            )
            .unwrap();
        (n > 0).then(|| c.last_insert_rowid())
    }

    pub fn create_session(c: &Connection, account: i64, hash: &str, expires_at_ms: i64) {
        c.execute(
            "INSERT INTO web_sessions (token_hash, account_id, expires_at_ms) VALUES (?1, ?2, ?3)",
            params![hash, account, expires_at_ms],
        )
        .unwrap();
    }

    pub fn find(c: &Connection, username: &str) -> Option<i64> {
        c.query_row(
            "SELECT id FROM accounts WHERE username = ?1",
            [username],
            |r| r.get(0),
        )
        .optional()
        .unwrap()
    }

    pub fn purge_expired_sessions(c: &Connection, now_ms: i64) {
        c.execute(
            "DELETE FROM web_sessions WHERE expires_at_ms <= ?1",
            [now_ms],
        )
        .unwrap();
    }

    pub fn list(c: &Connection) -> Vec<String> {
        let mut st = c
            .prepare("SELECT username FROM accounts ORDER BY username")
            .unwrap();
        st.query_map([], |r| r.get(0))
            .unwrap()
            .map(|x| x.unwrap())
            .collect()
    }
}

/// The pictures owner over a store a test opened itself.
fn pictures_of(store: &Arc<Store>) -> Pictures {
    Pictures::new(
        store.clone(),
        Arc::new(workoutd::clock::FixedClock::new(T0)),
    )
}

/// The `ha_options` row, as `slices::home_assistant`' store writes it.
mod ha_options {
    use rusqlite::{Connection, params};

    pub fn put(c: &Connection, body: &str, now_ms: i64) {
        c.execute(
            "INSERT INTO ha_options (id, body, updated_at_ms) VALUES (1, ?1, ?2) \
             ON CONFLICT(id) DO UPDATE SET body = excluded.body, updated_at_ms = excluded.updated_at_ms",
            params![body, now_ms],
        )
        .unwrap();
    }
}

/// The device rows the bookkeeping tests need, as `slices::devices`' store writes them.
mod devices {
    use rusqlite::{Connection, params};

    pub fn create(c: &Connection, name: &str, token_hash: &str, at: i64) -> i64 {
        c.execute(
            "INSERT INTO devices (name, token_hash, created_at_ms) VALUES (?1, ?2, ?3)",
            params![name, token_hash, at],
        )
        .unwrap();
        c.last_insert_rowid()
    }

    pub fn by_token(c: &Connection, token_hash: &str) -> i64 {
        c.query_row(
            "SELECT id FROM devices WHERE token_hash = ?1 AND revoked_at_ms IS NULL",
            [token_hash],
            |r| r.get(0),
        )
        .unwrap()
    }

    pub fn touch(c: &Connection, id: i64, now_ms: i64) {
        c.execute(
            "UPDATE devices SET last_seen_ms = ?1 WHERE id = ?2",
            params![now_ms, id],
        )
        .unwrap();
    }

    pub fn revoke(c: &Connection, id: i64, now_ms: i64) {
        c.execute(
            "UPDATE devices SET revoked_at_ms = ?1 WHERE id = ?2 AND revoked_at_ms IS NULL",
            params![now_ms, id],
        )
        .unwrap();
    }
}

/// The MCP token rows the bookkeeping tests need, as `slices::mcp_access`' store writes them.
mod mcp_tokens {
    use rusqlite::{Connection, params};

    /// Made by the first account (`store_with_everything` makes one).
    pub fn create(c: &Connection, name: &str, token_hash: &str, at: i64) -> i64 {
        c.execute(
            "INSERT INTO mcp_tokens (name, account_id, account_stamp, token_hash, created_at_ms) \
             VALUES (?1, (SELECT min(id) FROM accounts), 'stamp', ?2, ?3)",
            params![name, token_hash, at],
        )
        .unwrap();
        c.last_insert_rowid()
    }

    pub fn touch(c: &Connection, id: i64, now_ms: i64) {
        c.execute(
            "UPDATE mcp_tokens SET last_used_ms = ?1 WHERE id = ?2",
            params![now_ms, id],
        )
        .unwrap();
    }
}

/// A store with an account, a device, a web session and Home Assistant options, so the bookkeeping columns are there.
fn store_with_everything(dir: &std::path::Path) -> Arc<Store> {
    let store = Arc::new(Store::open(&dir.join("workout.db")).unwrap());
    with_connection(&store, |c| {
        let account = accounts::create(c, "owner", "phc-hash", T0).unwrap();
        accounts::create_session(c, account, "session-1", T0 + 1000);
        devices::create(c, "kitchen", "device-token-hash", T0);
        ha_options::put(c, r#"{"light":"light.gym"}"#, T0);
    });
    store
}

fn written(outcome: Backup) -> PathBuf {
    match outcome {
        Backup::Written(path) => path,
        Backup::Skipped { newest } => panic!("skipped, newest {newest}"),
        Backup::Kept { today } => panic!("kept {today}"),
    }
}

fn kept(outcome: Backup) -> String {
    match outcome {
        Backup::Kept { today } => today,
        other => panic!("not kept: {other:?}"),
    }
}

fn sha_of(path: &std::path::Path) -> String {
    workoutd::ids::sha256_hex(std::fs::read(path).unwrap())
}

#[test]
fn a_second_backup_on_one_day_keeps_the_first() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    log_one(&store, "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1", T0);
    let path = written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    let before = sha_of(&path);
    log_one(&store, "b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2", T0 + 1);
    let today = kept(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    assert_eq!(today, "workout-2026-12-24.db");
    assert_eq!(sha_of(&path), before);
}

#[test]
fn a_change_on_the_next_day_is_written() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    log_one(&store, "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1", T0);
    kept(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    let path = written(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
    assert_eq!(path, backups.join("workout-2026-12-25.db"));
}

#[test]
fn a_restart_after_a_bad_change_keeps_the_days_copy() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    let path = written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    let good = sha_of(&path);
    // A bad change, then the owner restarts the server (the first backup runs at start).
    log_one(&store, "badbadbadbadbadbadbadbadbadbad00", T0 + 5);
    drop(store);
    let store = Store::open(&dir.join("workout.db")).unwrap();
    kept(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    assert_eq!(sha_of(&path), good);
}

fn skipped(outcome: Backup) -> String {
    match outcome {
        Backup::Skipped { newest } => newest,
        Backup::Written(path) => panic!("written: {}", path.display()),
        Backup::Kept { today } => panic!("kept {today}"),
    }
}

fn log_one(store: &Arc<Store>, id: &str, at: i64) {
    let r = rec("set", id, at, W_DEV, 1, serde_json::json!({"reps": 5}));
    apply_versions(&records_of(store), &[r]).unwrap();
}

#[test]
fn no_backup_yet_is_written() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    let path = written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    assert_eq!(path, backups.join("workout-2026-12-24.db"));
}

#[test]
fn nothing_changed_is_skipped() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());

    let newest = skipped(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
    assert_eq!(newest, "workout-2026-12-24.db");
    // On the same day the first copy is kept (before any digest); after a restart (a new connection to the same file)
    // an unchanged database is still skipped.
    kept(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    drop(store);
    let store = Store::open(&dir.join("workout.db")).unwrap();
    skipped(backup_if_changed(&store, &backups, "2026-12-26").unwrap());
    // Reading the copy leaves nothing beside it (no `-wal`, `-shm`).
    let all: Vec<_> = std::fs::read_dir(&backups)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .collect();
    assert_eq!(all, ["workout-2026-12-24.db"]);
}

#[test]
fn a_data_change_is_written() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());

    log_one(&store, "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1", T0);
    written(backup_if_changed(&store, &backups, "2026-12-25").unwrap());

    // Settings, accounts and devices count too.
    with_connection(&store, |c| {
        ha_options::put(c, r#"{"light":"light.garage"}"#, T0)
    });
    written(backup_if_changed(&store, &backups, "2026-12-26").unwrap());
    with_connection(&store, |c| accounts::create(c, "guest", "phc-hash", T0));
    written(backup_if_changed(&store, &backups, "2026-12-27").unwrap());
    let id = with_connection(&store, |c| {
        devices::create(c, "garage", "other-token-hash", T0)
    });
    written(backup_if_changed(&store, &backups, "2026-12-28").unwrap());
    with_connection(&store, |c| devices::revoke(c, id, T0 + 5));
    written(backup_if_changed(&store, &backups, "2026-12-29").unwrap());
    let (_, _) = pictures::put_now(&pictures_of(&store), &[0xFF, 0xD8, 0xFF, 0xD9]).unwrap();
    written(backup_if_changed(&store, &backups, "2026-12-30").unwrap());
    assert_eq!(backup_names(&backups).len(), 7);
}

#[test]
fn a_bookkeeping_change_is_skipped() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());

    with_connection(&store, |c| {
        let device = devices::by_token(c, "device-token-hash");
        devices::touch(c, device, T0 + 60_000);
        let account = accounts::find(c, "owner").unwrap();
        accounts::create_session(c, account, "session-2", T0 + 9000);
        accounts::purge_expired_sessions(c, T0 + 5000);
        // The same options sent again: only the time moves.
        ha_options::put(c, r#"{"light":"light.gym"}"#, T0 + 70_000);
    });
    skipped(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
}

#[test]
fn an_unreadable_newest_backup_is_written() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    // A newer file that is not a database: no telling what it holds, so a new copy is made.
    std::fs::write(backups.join("workout-2026-12-25.db"), b"not a database").unwrap();
    let path = written(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
    let copy = Store::open(&path).unwrap();
    assert_eq!(with_connection(&copy, accounts::list), ["owner"]);

    // An empty file, and a database of something else.
    std::fs::write(backups.join("workout-2026-12-26.db"), b"").unwrap();
    written(backup_if_changed(&store, &backups, "2026-12-26").unwrap());
    rusqlite::Connection::open(backups.join("workout-2026-12-27.db"))
        .unwrap()
        .execute_batch("CREATE TABLE other (x)")
        .unwrap();
    written(backup_if_changed(&store, &backups, "2026-12-27").unwrap());
}

#[test]
fn seven_different_states_are_kept() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    for day in 20..=27 {
        log_one(
            &store,
            &format!("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1{day}"),
            T0 + day,
        );
        written(backup_if_changed(&store, &backups, &format!("2026-12-{day}")).unwrap());
        // A second run on the same day keeps the day's copy.
        kept(backup_if_changed(&store, &backups, &format!("2026-12-{day}")).unwrap());
        prune(&backups, 7).unwrap();
    }
    let expected: Vec<String> = (21..=27)
        .map(|d| format!("workout-2026-12-{d}.db"))
        .collect();
    assert_eq!(backup_names(&backups), expected);
}

#[test]
fn using_a_token_alone_makes_no_new_backup() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let id = with_connection(&store, |c| mcp_tokens::create(c, "Claude", "mcp-hash", T0));
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    with_connection(&store, |c| mcp_tokens::touch(c, id, T0 + 60_000));
    skipped(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
}

#[test]
fn a_new_token_makes_a_new_backup() {
    let dir = temp_dir();
    let store = store_with_everything(&dir);
    let backups = dir.join("backup");
    written(backup_if_changed(&store, &backups, "2026-12-24").unwrap());
    with_connection(&store, |c| mcp_tokens::create(c, "Claude", "mcp-hash", T0));
    written(backup_if_changed(&store, &backups, "2026-12-25").unwrap());
}

#[test]
fn a_copy_carries_its_place_in_the_log() {
    use workoutd::slices::db::change_log::{LogReader, Place, place_of_copy};
    let dir = temp_dir();
    let store = Store::open_for_server(
        &dir.join("workout.db"),
        &dir.join("backup"),
        &dir.join("changes"),
        "2026-12-30",
    )
    .unwrap();
    let (id, n): (String, i64) = with_connection(&store, |c| {
        c.query_row("SELECT log_id, n FROM change_log_state", [], |r| {
            Ok((r.get(0)?, r.get(1)?))
        })
        .unwrap()
    });
    let copy = backup_once(&store, &dir.join("backup"), "2026-12-30").unwrap();
    let reader = LogReader::open_current(&dir.join("changes"), &id).unwrap();
    assert_eq!(
        place_of_copy(&copy, &reader).unwrap(),
        Some(Place { log_id: id, n })
    );
}

#[test]
fn the_state_table_does_not_count_as_a_change() {
    let dir = temp_dir();
    let backups = dir.join("backup");
    let store = Store::open_for_server(
        &dir.join("workout.db"),
        &backups,
        &dir.join("changes"),
        "2026-12-30",
    )
    .unwrap();
    assert!(matches!(
        backup_if_changed(&store, &backups, "2026-12-30").unwrap(),
        Backup::Written(_)
    ));
    with_connection(&store, |c| {
        c.execute("UPDATE change_log_state SET n = n + 5", [])
    })
    .unwrap();
    assert!(matches!(
        backup_if_changed(&store, &backups, "2026-12-31").unwrap(),
        Backup::Skipped { .. }
    ));
}
