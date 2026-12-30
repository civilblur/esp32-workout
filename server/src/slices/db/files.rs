//! The files of a restore (spec "Restore"): which copy a name means, whether it can be restored, the live
//! database's place, the safety copy, the build beside the live database, the swap, and removing a kept copy.

use super::backup::{copy_named, open_immutable};
use super::change_log::{Place, stored_place, sync_dir};
use super::{SCHEMA_VERSION, StoreError};
use rusqlite::{Connection, OpenFlags, OptionalExtension};
use std::path::{Path, PathBuf};

/// A refusal: the line printed, exit 1, nothing changed.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Refusal(pub String);

impl std::fmt::Display for Refusal {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(&self.0)
    }
}

/// The file name a copy's short name means: a day `YYYY-MM-DD`, `before-restore-<stamp>`, `after-restore-<stamp>`,
/// `pre-v<N>-<day>`, or the whole file name. `None` for a name that is a path.
fn file_name_of(name: &str) -> Option<String> {
    if name.is_empty() || name.contains('/') || name.contains('\\') || name.contains("..") {
        return None;
    }
    if name.starts_with("workout-") && name.ends_with(".db") || name.starts_with("damaged-") {
        return Some(name.to_string());
    }
    Some(format!("workout-{name}.db"))
}

/// The copy `name` means in `backup_dir`; refused when it is a path or there is no such file.
pub(in crate::slices) fn resolve_copy(backup_dir: &Path, name: &str) -> Result<PathBuf, Refusal> {
    let file = file_name_of(name)
        .filter(|f| f.ends_with(".db"))
        .ok_or_else(|| {
            Refusal(format!(
                "{name:?} is not the name of a copy in the backup folder"
            ))
        })?;
    let path = backup_dir.join(&file);
    if !path.is_file() {
        return Err(Refusal(format!(
            "there is no copy {file} in {}",
            backup_dir.display()
        )));
    }
    Ok(path)
}

/// What a copy holds, for the list and the summary.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CopyFacts {
    pub name: String,
    pub made_ms: i64,
    pub bytes: u64,
    pub records: i64,
    pub sets: i64,
    pub pictures: i64,
    pub accounts: i64,
    pub place: Option<Place>,
}

/// Checks a copy can be restored (opened read-only and immutable): `integrity_check` is `ok` and its version is one
/// this server knows. Its facts.
pub(in crate::slices) fn check_copy(copy: &Path) -> Result<CopyFacts, Refusal> {
    let name = copy
        .file_name()
        .and_then(|n| n.to_str())
        .unwrap_or_default()
        .to_string();
    let refuse = |why: String| Refusal(format!("{name} cannot be restored: {why}"));
    let meta = std::fs::metadata(copy).map_err(|e| refuse(e.to_string()))?;
    let c = open_immutable(copy).map_err(|e| refuse(e.to_string()))?;
    let integrity: String = c
        .query_row("PRAGMA integrity_check", [], |r| r.get(0))
        .map_err(|e| refuse(format!("it is damaged ({e})")))?;
    if integrity != "ok" {
        return Err(refuse(format!("it is damaged ({integrity})")));
    }
    let version: i64 = c
        .query_row("PRAGMA user_version", [], |r| r.get(0))
        .map_err(|e| refuse(e.to_string()))?;
    if version < 1 {
        return Err(refuse("it is not a copy of this server's database".into()));
    }
    if version > SCHEMA_VERSION {
        return Err(refuse(format!(
            "it is version {version}, this server knows up to {SCHEMA_VERSION}"
        )));
    }
    let count = |sql: &str| -> Result<i64, Refusal> {
        c.query_row(sql, [], |r| r.get(0))
            .map_err(|e| refuse(e.to_string()))
    };
    let made_ms = meta
        .modified()
        .ok()
        .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
        .map_or(0, |d| d.as_millis() as i64);
    Ok(CopyFacts {
        name: name.clone(),
        made_ms,
        bytes: meta.len(),
        records: count("SELECT count(*) FROM records")?,
        sets: count("SELECT count(*) FROM records WHERE kind = 'set' AND hidden = 0")?,
        pictures: count("SELECT count(*) FROM pictures")?,
        accounts: count("SELECT count(*) FROM accounts")?,
        place: stored_place(copy).map_err(|e| refuse(e.to_string()))?,
    })
}

/// The live database's place in its log, read without the log; `None` when it cannot be read (damaged, not a
/// database) or has no place (before v4).
pub(in crate::slices) fn live_place(db: &Path) -> Result<Option<Place>, StoreError> {
    let read = || -> Result<Option<Place>, rusqlite::Error> {
        let c = Connection::open_with_flags(
            db,
            OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX,
        )?;
        c.query_row(
            "SELECT log_id, n FROM change_log_state WHERE id = 1",
            [],
            |r| {
                Ok(Place {
                    log_id: r.get(0)?,
                    n: r.get(1)?,
                })
            },
        )
        .optional()
    };
    Ok(read().ok().flatten())
}

/// The live database before a restore.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Live {
    /// Its place in its change log.
    Placed(Place),
    /// It can be read but has no change log place (from before version 4).
    NoPlace,
    /// It cannot be read (missing, not a database, damaged): the safety copy keeps its files as they are.
    Unreadable,
}

/// The live database's place, read as the safety copy reads it (opened read-write so a `-wal` is read with it, never
/// checkpointed on close; `quick_check` must pass), so it is `Unreadable` exactly when the safety copy keeps the files
/// as they are. Only a restore calls it, under the server lock.
pub(in crate::slices) fn live_state(db: &Path) -> Live {
    let read = || -> Result<Option<Place>, StoreError> {
        let c = open_live(db)?;
        let check: String = c.query_row("PRAGMA quick_check", [], |r| r.get(0))?;
        if check != "ok" {
            return Err(StoreError::Internal(check));
        }
        let has_state: i64 = c.query_row(
            "SELECT count(*) FROM sqlite_schema WHERE type = 'table' AND name = 'change_log_state'",
            [],
            |r| r.get(0),
        )?;
        if has_state == 0 {
            return Ok(None);
        }
        Ok(c.query_row(
            "SELECT log_id, n FROM change_log_state WHERE id = 1",
            [],
            |r| {
                Ok(Place {
                    log_id: r.get(0)?,
                    n: r.get(1)?,
                })
            },
        )
        .optional()?)
    };
    match read() {
        Ok(Some(p)) => Live::Placed(p),
        Ok(None) => Live::NoPlace,
        Err(_) => Live::Unreadable,
    }
}

/// Opens the live database read-write without checkpointing on close, after checking it is a database at all (a file
/// that is not is never opened, so nothing beside it, a `-wal`, is touched).
fn open_live(db: &Path) -> Result<Connection, StoreError> {
    let mut magic = [0u8; 16];
    std::io::Read::read_exact(
        &mut std::fs::File::open(db).map_err(StoreError::Io)?,
        &mut magic,
    )
    .map_err(StoreError::Io)?;
    if &magic != b"SQLite format 3\0" {
        return Err(StoreError::Internal("not a database".into()));
    }
    let c = Connection::open_with_flags(
        db,
        OpenFlags::SQLITE_OPEN_READ_WRITE | OpenFlags::SQLITE_OPEN_NO_MUTEX,
    )?;
    // Closing must not checkpoint a `-wal` into a database that may be damaged: the files stay as they were.
    c.set_db_config(
        rusqlite::config::DbConfig::SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE,
        true,
    )?;
    Ok(c)
}

/// Moves every page of the live database's `-wal` into the file and empties the `-wal`
/// (`wal_checkpoint(TRUNCATE)`), right after its safety copy holds them: the swap then never removes a `-wal` with
/// pages in it (a cut between that removal and the rename would lose them).
pub(in crate::slices) fn checkpoint_live(db: &Path) -> Result<(), StoreError> {
    let c = open_live(db)?;
    let (busy, _, _): (i64, i64, i64) =
        c.query_row("PRAGMA wal_checkpoint(TRUNCATE)", [], |r| {
            Ok((r.get(0)?, r.get(1)?, r.get(2)?))
        })?;
    if busy != 0 {
        return Err(StoreError::Internal(
            "the live database is in use: its -wal cannot be emptied".into(),
        ));
    }
    Ok(())
}

/// Records `db` holds that `copy` does not hold as they are (new, or a different version: kind, hidden, data, writer
/// or time): what an uncovered restore of `copy` leaves out of the live database (they stay in its safety copy).
/// Counted by id, so it does not depend on either database's change numbers.
pub(in crate::slices) fn records_not_in(db: &Path, copy: &Path) -> Result<i64, StoreError> {
    type Row = (String, bool, String, String, i64);
    let rows = |path: &Path| -> Result<std::collections::HashMap<String, Row>, StoreError> {
        let c = open_immutable(path)?;
        let mut st =
            c.prepare("SELECT id, kind, hidden, data, writer, changed_at_ms FROM records")?;
        let out = st
            .query_map([], |r| {
                Ok((
                    r.get::<_, String>(0)?,
                    (
                        r.get::<_, String>(1)?,
                        r.get::<_, i64>(2)? != 0,
                        r.get::<_, String>(3)?,
                        r.get::<_, String>(4)?,
                        r.get::<_, i64>(5)?,
                    ),
                ))
            })?
            .collect::<Result<_, _>>()?;
        Ok(out)
    };
    let (live, old) = (rows(db)?, rows(copy)?);
    Ok(live
        .iter()
        .filter(|(id, row)| old.get(*id) != Some(row))
        .count() as i64)
}

/// The safety copy a restore makes first.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum SafetyCopy {
    /// `backup/workout-before-restore-<stamp>.db`, made as a backup.
    Copy(PathBuf),
    /// The live database could not be read: its files as they were, in `backup/damaged-<stamp>/`.
    Damaged(PathBuf),
}

/// The live database and the files SQLite keeps beside it.
fn db_files(db: &Path) -> [PathBuf; 4] {
    let with = |suffix: &str| {
        let mut s = db.as_os_str().to_owned();
        s.push(suffix);
        PathBuf::from(s)
    };
    [
        db.to_path_buf(),
        with("-wal"),
        with("-shm"),
        with("-journal"),
    ]
}

/// Copies the live database before a restore: as a backup (`.tmp`, `VACUUM INTO`, no `db_id`, 0600, rename, folder
/// `fsync`), or, when it cannot be read, its four files as they are into `damaged-<stamp>/`.
pub(in crate::slices) fn safety_copy(
    db: &Path,
    backup_dir: &Path,
    stamp: &str,
) -> Result<SafetyCopy, StoreError> {
    let name = format!("workout-before-restore-{stamp}.db");
    let made = (|| -> Result<PathBuf, StoreError> {
        let c = open_live(db)?;
        let check: String = c.query_row("PRAGMA quick_check", [], |r| r.get(0))?;
        if check != "ok" {
            return Err(StoreError::Internal(check));
        }
        copy_named(&c, backup_dir, &name)
    })();
    match made {
        Ok(path) => {
            sync_dir(backup_dir).map_err(StoreError::Io)?;
            Ok(SafetyCopy::Copy(path))
        }
        Err(e) => {
            eprintln!(
                "the live database could not be copied ({e}): its files are kept as they are"
            );
            let _ = std::fs::remove_file(backup_dir.join(format!("{name}.tmp")));
            let kept = backup_dir.join(format!("damaged-{stamp}"));
            private_dir(&kept)?;
            for f in db_files(db) {
                if f.exists() {
                    let to = kept.join(f.file_name().unwrap_or_default());
                    std::fs::copy(&f, &to).map_err(StoreError::Io)?;
                    set_private(&to)?;
                    std::fs::File::open(&to)
                        .and_then(|f| f.sync_all())
                        .map_err(StoreError::Io)?;
                }
            }
            sync_dir(&kept).map_err(StoreError::Io)?;
            sync_dir(backup_dir).map_err(StoreError::Io)?;
            Ok(SafetyCopy::Damaged(kept))
        }
    }
}

fn private_dir(dir: &Path) -> Result<(), StoreError> {
    std::fs::create_dir_all(dir).map_err(StoreError::Io)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(dir, std::fs::Permissions::from_mode(0o700))
            .map_err(StoreError::Io)?;
    }
    Ok(())
}

fn set_private(file: &Path) -> Result<(), StoreError> {
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(file, std::fs::Permissions::from_mode(0o600))
            .map_err(StoreError::Io)?;
    }
    Ok(())
}

/// The restored database is built at `<db>.restore` (`workout.db.restore`), a copy of `copy`: 0600, `fsync`ed. A
/// leftover one is removed first.
pub(in crate::slices) fn build_beside(copy: &Path, db: &Path) -> Result<PathBuf, StoreError> {
    let mut s = db.as_os_str().to_owned();
    s.push(".restore");
    let built = PathBuf::from(s);
    discard(&built);
    std::fs::copy(copy, &built).map_err(StoreError::Io)?;
    set_private(&built)?;
    std::fs::File::open(&built)
        .and_then(|f| f.sync_all())
        .map_err(StoreError::Io)?;
    Ok(built)
}

/// Puts the built database in place of the live one: a leftover `-wal`, `-shm`, `-journal` of the live database
/// removed, then one `rename` in one folder, then the folder `fsync`ed. The build must be closed and checkpointed: a
/// `-wal` with content beside it is refused. When the live database was copied (`live_copied`), it was checkpointed
/// after its copy: a live `-wal` with pages in it is refused too (it is never removed).
///
/// An error means nothing was swapped. Once the rename is done the restore is done: a folder `fsync` that fails then
/// is `Swapped::NotSynced` (the swap may not survive a power cut), never an error.
pub(in crate::slices) fn swap_in(
    built: &Path,
    db: &Path,
    live_copied: bool,
) -> Result<Swapped, StoreError> {
    let [_, built_wal, _, _] = db_files(built);
    if std::fs::metadata(&built_wal).is_ok_and(|m| m.len() > 0) {
        return Err(StoreError::Internal(
            "the restored database still has a -wal: it was not closed".into(),
        ));
    }
    let [_, wal, shm, journal] = db_files(db);
    if live_copied && std::fs::metadata(&wal).is_ok_and(|m| m.len() > 0) {
        return Err(StoreError::Internal(
            "the live database's -wal still holds pages: it is not removed".into(),
        ));
    }
    for f in [wal, shm, journal] {
        match std::fs::remove_file(&f) {
            Err(e) if e.kind() != std::io::ErrorKind::NotFound => return Err(StoreError::Io(e)),
            _ => {}
        }
    }
    std::fs::rename(built, db).map_err(StoreError::Io)?;
    discard(built);
    let folder = db.parent().unwrap_or(Path::new("."));
    #[cfg(test)]
    if FAIL_SYNC_AFTER_RENAME.with(|f| f.replace(false)) {
        return Ok(Swapped::NotSynced("test: fsync refused".into()));
    }
    match sync_dir(folder) {
        Ok(()) => Ok(Swapped::Synced),
        Err(e) => Ok(Swapped::NotSynced(e.to_string())),
    }
}

/// What `swap_in` did once it renamed.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Swapped {
    Synced,
    /// The rename happened but the folder could not be `fsync`ed: the restore is done, but a power cut now could undo
    /// it.
    NotSynced(String),
}

#[cfg(test)]
thread_local! {
    /// The folder `fsync` after the swap's rename fails once (a test of a post-rename failure).
    pub(in crate::slices) static FAIL_SYNC_AFTER_RENAME: std::cell::Cell<bool> =
        const { std::cell::Cell::new(false) };
}

/// A whole copy of `s` as `<backup_dir>/<name>` (as a backup: `.tmp`, `VACUUM INTO`, no `db_id`, 0600, rename), the
/// folder `fsync`ed.
pub(in crate::slices) fn copy_store(
    s: &super::Store,
    backup_dir: &Path,
    name: &str,
) -> Result<PathBuf, StoreError> {
    let path = copy_named(&s.lock(), backup_dir, name)?;
    sync_dir(backup_dir).map_err(StoreError::Io)?;
    Ok(path)
}

/// `fsync`s a file.
pub(in crate::slices) fn sync_file(path: &Path) -> Result<(), StoreError> {
    std::fs::File::open(path)
        .and_then(|f| f.sync_all())
        .map_err(StoreError::Io)
}

/// Refuses a data folder this process does not own (a restore as root would leave files the server cannot open):
/// the folder's owner against the effective user id; nothing is written.
pub(in crate::slices) fn check_owner(data_dir: &Path) -> Result<(), Refusal> {
    #[cfg(unix)]
    {
        use std::os::unix::fs::MetadataExt;
        let refuse =
            || Refusal("run as the server's user: the data folder is not this user's".into());
        let owner = std::fs::metadata(data_dir).map_err(|_| refuse())?.uid();
        if owner != super::backup::effective_uid() {
            return Err(refuse());
        }
    }
    Ok(())
}

/// The `server_writer` in a database's `meta` (a copy, opened immutable; the live database, read-only), if it can be
/// read.
pub(in crate::slices) fn server_writer_of(db: &Path) -> Option<String> {
    let c = open_immutable(db).ok()?;
    c.query_row(
        "SELECT value FROM meta WHERE key = 'server_writer'",
        [],
        |r| r.get::<_, String>(0),
    )
    .optional()
    .ok()
    .flatten()
    .filter(|w| !w.is_empty())
}

/// Removes a build and the files beside it (best effort).
pub(in crate::slices) fn discard(built: &Path) {
    for f in db_files(built) {
        let _ = std::fs::remove_file(f);
    }
}

/// Removes a kept copy: only a `before-restore-…`, `after-restore-…`, `pre-v…` copy or a `damaged-…` folder (daily
/// copies go by themselves). Returns the bytes removed.
pub(in crate::slices) fn remove_copy(backup_dir: &Path, name: &str) -> Result<u64, Refusal> {
    let file = file_name_of(name).ok_or_else(|| {
        Refusal(format!(
            "{name:?} is not the name of a copy in the backup folder"
        ))
    })?;
    let removable = [
        "workout-before-restore-",
        "workout-after-restore-",
        "workout-pre-v",
        "damaged-",
    ]
    .iter()
    .any(|p| file.starts_with(p));
    if !removable {
        return Err(Refusal(format!(
            "{file} is a daily copy: daily copies go by themselves; only a before-restore, after-restore, pre-v or damaged copy is removed"
        )));
    }
    let path = backup_dir.join(&file);
    let io = |e: std::io::Error| Refusal(format!("{file} could not be removed: {e}"));
    let meta = std::fs::symlink_metadata(&path).map_err(|_| {
        Refusal(format!(
            "there is no copy {file} in {}",
            backup_dir.display()
        ))
    })?;
    let bytes = if meta.is_dir() {
        let mut total = 0;
        for e in std::fs::read_dir(&path).map_err(io)? {
            total += e.map_err(io)?.metadata().map_err(io)?.len();
        }
        std::fs::remove_dir_all(&path).map_err(io)?;
        total
    } else {
        std::fs::remove_file(&path).map_err(io)?;
        meta.len()
    };
    sync_dir(backup_dir).map_err(io)?;
    Ok(bytes)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::slices::db::Store;

    fn temp_dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!(
            "workoutd-files-{name}-{}-{}",
            std::process::id(),
            crate::ids::random_hex(4)
        ));
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A data folder with a live database (with a log) and one daily backup of it.
    fn data(name: &str) -> (PathBuf, PathBuf, PathBuf) {
        let dir = temp_dir(name);
        let (db, backups) = (dir.join("workout.db"), dir.join("backup"));
        let s = Store::open_for_server(&db, &backups, &dir.join("changes"), "2026-12-29").unwrap();
        crate::slices::db::backup::backup_once(&s, &backups, "2026-12-29").unwrap();
        drop(s);
        (dir, db, backups)
    }

    #[test]
    fn the_owner_check_writes_nothing() {
        let dir = temp_dir("owner");
        // A link where a probe file would go must not be followed.
        let target = dir.join("target");
        std::os::unix::fs::symlink(&target, dir.join(".restore-owner-check")).unwrap();
        check_owner(&dir).unwrap();
        assert!(!target.exists());
        let names: Vec<String> = std::fs::read_dir(&dir)
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .collect();
        assert_eq!(names, [".restore-owner-check"]);
    }

    #[test]
    fn the_writer_is_read_from_a_copy() {
        let (_dir, db, backups) = data("writer");
        let live = server_writer_of(&db).unwrap();
        assert_eq!(live.len(), 32);
        assert_eq!(
            server_writer_of(&backups.join("workout-2026-12-29.db")),
            Some(live)
        );
    }

    #[test]
    fn names_resolve_and_paths_are_refused() {
        let dir = temp_dir("names");
        for f in [
            "workout-2026-12-29.db",
            "workout-before-restore-20261230T201500Z.db",
            "workout-pre-v4-2026-12-30.db",
        ] {
            std::fs::write(dir.join(f), b"x").unwrap();
        }
        let r = |n: &str| resolve_copy(&dir, n);
        assert_eq!(r("2026-12-29").unwrap(), dir.join("workout-2026-12-29.db"));
        assert_eq!(
            r("before-restore-20261230T201500Z").unwrap(),
            dir.join("workout-before-restore-20261230T201500Z.db")
        );
        assert_eq!(
            r("pre-v4-2026-12-30").unwrap(),
            dir.join("workout-pre-v4-2026-12-30.db")
        );
        assert_eq!(
            r("workout-2026-12-29.db").unwrap(),
            dir.join("workout-2026-12-29.db")
        );
        for bad in ["../x", "a/b", "..", "2026-12-28", ""] {
            assert!(r(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn a_damaged_copy_is_refused() {
        let (_dir, _db, backups) = data("damaged");
        let copy = backups.join("workout-2026-12-29.db");
        let facts = check_copy(&copy).unwrap();
        assert_eq!(facts.name, "workout-2026-12-29.db");
        assert!(facts.place.is_some());
        let mut bytes = std::fs::read(&copy).unwrap();
        // Flip the start of every page after the first (each b-tree page's header).
        let page = 4096;
        for p in 1..bytes.len() / page {
            for b in &mut bytes[p * page..p * page + 12] {
                *b ^= 0x5A;
            }
        }
        std::fs::write(&copy, bytes).unwrap();
        assert!(check_copy(&copy).is_err());
    }

    #[test]
    fn a_newer_copy_is_refused() {
        let (_dir, _db, backups) = data("newer");
        let copy = backups.join("workout-2026-12-29.db");
        rusqlite::Connection::open(&copy)
            .unwrap()
            .execute_batch(&format!("PRAGMA user_version = {}", SCHEMA_VERSION + 1))
            .unwrap();
        let err = check_copy(&copy).unwrap_err();
        assert!(err.0.contains("version"), "{}", err.0);
    }

    #[test]
    fn live_place_reads_the_state_row() {
        let (_dir, db, _backups) = data("live");
        let place = live_place(&db).unwrap().unwrap();
        assert!(place.n >= 1);
        assert_eq!(place.log_id.len(), 32);
    }

    #[test]
    fn live_place_of_garbage_is_none() {
        let dir = temp_dir("garbage");
        let db = dir.join("workout.db");
        std::fs::write(&db, vec![0x42u8; 8192]).unwrap();
        assert_eq!(live_place(&db).unwrap(), None);
    }

    #[test]
    fn the_safety_copy_has_no_db_id_and_its_place() {
        let (_dir, db, backups) = data("safety");
        let live = live_place(&db).unwrap();
        let SafetyCopy::Copy(path) = safety_copy(&db, &backups, "20261230T201500Z").unwrap() else {
            panic!("damaged")
        };
        assert_eq!(
            path,
            backups.join("workout-before-restore-20261230T201500Z.db")
        );
        let facts = check_copy(&path).unwrap();
        assert_eq!(facts.place, live);
        let c = crate::slices::db::backup::open_immutable(&path).unwrap();
        let db_id: Option<String> = c
            .query_row("SELECT value FROM meta WHERE key = 'db_id'", [], |r| {
                r.get(0)
            })
            .optional()
            .unwrap();
        assert_eq!(db_id, None);
        use std::os::unix::fs::PermissionsExt;
        assert_eq!(
            std::fs::metadata(&path).unwrap().permissions().mode() & 0o777,
            0o600
        );
    }

    #[test]
    fn a_damaged_live_database_is_kept_as_its_files() {
        let dir = temp_dir("damagedlive");
        let (db, backups) = (dir.join("workout.db"), dir.join("backup"));
        std::fs::write(&db, vec![0x42u8; 8192]).unwrap();
        std::fs::write(dir.join("workout.db-wal"), b"wal").unwrap();
        let SafetyCopy::Damaged(kept) = safety_copy(&db, &backups, "20261230T201500Z").unwrap()
        else {
            panic!("not damaged")
        };
        assert_eq!(kept, backups.join("damaged-20261230T201500Z"));
        assert_eq!(
            std::fs::read(kept.join("workout.db")).unwrap(),
            vec![0x42u8; 8192]
        );
        assert_eq!(std::fs::read(kept.join("workout.db-wal")).unwrap(), b"wal");
        assert!(!kept.join("workout.db-shm").exists());
    }

    #[test]
    fn swap_in_replaces_and_leaves_no_wal() {
        let (dir, db, backups) = data("swap");
        std::fs::write(dir.join("workout.db-wal"), b"old wal").unwrap();
        std::fs::write(dir.join("workout.db-shm"), b"old shm").unwrap();
        let copy = backups.join("workout-2026-12-29.db");
        let built = build_beside(&copy, &db).unwrap();
        assert_eq!(built, dir.join("workout.db.restore"));
        // The live database was not copied (its files are in `damaged-…`): its leftovers go.
        assert_eq!(swap_in(&built, &db, false).unwrap(), Swapped::Synced);
        assert!(!built.exists());
        assert!(!dir.join("workout.db-wal").exists());
        assert!(!dir.join("workout.db-shm").exists());
        assert_eq!(std::fs::read(&db).unwrap(), std::fs::read(&copy).unwrap());
        // discard of nothing is fine.
        discard(&built);
    }

    #[test]
    fn swap_in_never_removes_a_live_wal_with_pages_once_copied() {
        let (dir, db, backups) = data("swapwal");
        std::fs::write(dir.join("workout.db-wal"), b"committed pages").unwrap();
        let copy = backups.join("workout-2026-12-29.db");
        let built = build_beside(&copy, &db).unwrap();
        let live = std::fs::read(&db).unwrap();
        assert!(swap_in(&built, &db, true).is_err());
        assert_eq!(
            std::fs::read(dir.join("workout.db-wal")).unwrap(),
            b"committed pages"
        );
        assert_eq!(std::fs::read(&db).unwrap(), live);
    }

    #[test]
    fn checkpoint_live_moves_the_wal_into_the_file() {
        let (dir, db, _backups) = data("ckpt");
        // Committed pages only in the `-wal`, as a killed server leaves them.
        let c = Connection::open(&db).unwrap();
        c.set_db_config(
            rusqlite::config::DbConfig::SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE,
            true,
        )
        .unwrap();
        c.execute_batch(
            "PRAGMA journal_mode = WAL; PRAGMA wal_autocheckpoint = 0; \
             INSERT INTO meta (key, value) VALUES ('only_in_wal', '1');",
        )
        .unwrap();
        drop(c);
        let wal = dir.join("workout.db-wal");
        assert!(std::fs::metadata(&wal).unwrap().len() > 0);
        checkpoint_live(&db).unwrap();
        assert_eq!(std::fs::metadata(&wal).map_or(0, |m| m.len()), 0);
        // The file alone holds the row now.
        let _ = std::fs::remove_file(&wal);
        let _ = std::fs::remove_file(dir.join("workout.db-shm"));
        let c = open_immutable(&db).unwrap();
        let v: String = c
            .query_row(
                "SELECT value FROM meta WHERE key = 'only_in_wal'",
                [],
                |r| r.get(0),
            )
            .unwrap();
        assert_eq!(v, "1");
    }

    #[test]
    fn remove_copy_refuses_a_daily_copy() {
        let (_dir, db, backups) = data("remove");
        assert!(remove_copy(&backups, "2026-12-29").is_err());
        assert!(backups.join("workout-2026-12-29.db").exists());
        safety_copy(&db, &backups, "20261230T201500Z").unwrap();
        let size = std::fs::metadata(backups.join("workout-before-restore-20261230T201500Z.db"))
            .unwrap()
            .len();
        assert_eq!(
            remove_copy(&backups, "before-restore-20261230T201500Z").unwrap(),
            size
        );
        assert!(
            !backups
                .join("workout-before-restore-20261230T201500Z.db")
                .exists()
        );
        assert!(remove_copy(&backups, "../workout.db").is_err());
    }
}
