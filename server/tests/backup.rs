mod common;

use common::*;
use std::collections::HashMap;
use std::path::PathBuf;
use workoutd::config::Config;
use workoutd::seed::{ensure_seeded, seed_records};
use workoutd::store::backup::{backup_once, private_files, prune};
use workoutd::store::pictures;
use workoutd::store::records::{apply_records, count, get};
use workoutd::store::{Store, db_id};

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
    let store = Store::open(&dir.join("workout.db")).unwrap();
    ensure_seeded(&mut store.lock(), T0).unwrap();

    let path = backup_once(&store.lock(), &backups, "2026-12-24").unwrap();
    assert_eq!(path, backups.join("workout-2026-12-24.db"));
    let copy = Store::open(&path).unwrap();
    assert_eq!(count(&copy.lock()).unwrap(), 23);
    drop(copy);

    let mut hidden = seed_records().remove(0);
    hidden.hidden = true;
    hidden.changed_at_ms = T0;
    hidden.writer = W_DEV.to_string();
    apply_records(&mut store.lock(), std::slice::from_ref(&hidden), T0).unwrap();
    std::fs::write(backups.join("workout-2026-12-24.db.tmp"), b"stale").unwrap();

    backup_once(&store.lock(), &backups, "2026-12-24").unwrap();
    let copy = Store::open(&path).unwrap();
    assert!(
        get(&copy.lock(), &hidden.id)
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
    let store = Store::open(&dir.join("workout.db")).unwrap();
    let bytes = [0xFF, 0xD8, 0xFF, 0xD9];
    let (id, _) = pictures::put(&store.lock(), &bytes, T0).unwrap();

    let path = backup_once(&store.lock(), &dir.join("backup"), "2026-12-24").unwrap();
    let copy = Store::open(&path).unwrap();
    assert_eq!(
        pictures::get(&copy.lock(), &id).unwrap().as_deref(),
        Some(&bytes[..])
    );
}

#[test]
fn restored_copy_gets_a_new_db_id_each_time() {
    let dir = temp_dir();
    let backups = dir.join("backup");
    let store = Store::open(&dir.join("workout.db")).unwrap();
    let live = db_id(&store.lock()).unwrap();

    let path = backup_once(&store.lock(), &backups, "2026-12-24").unwrap();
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
            let id = db_id(&s.lock()).unwrap();
            assert!(workoutd::ids::is_id(&id));
            id
        })
        .collect();
    assert_ne!(restored[0], restored[1]);
    assert!(!restored.contains(&live));
    assert_eq!(db_id(&store.lock()).unwrap(), live);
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
    let path = backup_once(&store.lock(), &new, "2026-12-24").unwrap();
    assert_eq!((mode(&new), mode(&path)), (0o700, 0o600));

    // A directory that is already there and open to others is tightened.
    let old = dir.join("old");
    std::fs::create_dir(&old).unwrap();
    std::fs::set_permissions(&old, std::fs::Permissions::from_mode(0o755)).unwrap();
    let path = backup_once(&store.lock(), &old, "2026-12-24").unwrap();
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

    private_files(&dir.join("workout.db"), &backups).unwrap();

    assert_eq!((mode(&outside), mode(&other)), (0o644, 0o644));
}
