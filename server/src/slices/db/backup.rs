//! The daily copy of the database (R34, R44) and the private directories it and the database live in.

use super::{Store, StoreError};
use crate::day::Day;
use rusqlite::types::ValueRef;
use rusqlite::{Connection, OpenFlags};
use sha2::{Digest, Sha256};
use std::path::{Path, PathBuf};

/// Creates `dir` (and missing parents) for the owner only, and takes group and others off one that is already there.
/// The database holds password and token hashes and the training history.
pub fn private_dir(dir: &Path) -> std::io::Result<()> {
    #[cfg(unix)]
    {
        use std::os::unix::fs::{DirBuilderExt, PermissionsExt};
        std::fs::DirBuilder::new()
            .recursive(true)
            .mode(0o700)
            .create(dir)?;
        let mode = std::fs::metadata(dir)?.permissions().mode();
        if mode & 0o077 != 0 {
            std::fs::set_permissions(dir, std::fs::Permissions::from_mode(mode & !0o077))?;
        }
    }
    #[cfg(not(unix))]
    std::fs::create_dir_all(dir)?;
    Ok(())
}

/// `private_dir`, or, when that fails, accepts a directory nobody else can write into: owned by the server's user or
/// root, with no group or other write bit (a mount the server may not chmod).
pub fn private_or_safe_dir(dir: &Path) -> Result<(), String> {
    let Err(e) = private_dir(dir) else {
        return Ok(());
    };
    if only_owner_writes(dir) {
        eprintln!("cannot make {} private: {e}", dir.display());
        return Ok(());
    }
    Err(format!(
        "cannot make {} private: {e} (it must be a directory owned by the server's user or root, \
         not writable by group or others)",
        dir.display()
    ))
}

#[cfg(unix)]
unsafe extern "C" {
    /// POSIX `geteuid(2)`; declared here because std has no call for it. It cannot fail.
    safe fn geteuid() -> u32;
}

/// This process's effective user id.
#[cfg(unix)]
pub(in crate::slices) fn effective_uid() -> u32 {
    geteuid()
}

#[cfg(unix)]
fn only_owner_writes(dir: &Path) -> bool {
    use std::os::unix::fs::MetadataExt;
    std::fs::metadata(dir).is_ok_and(|m| {
        m.is_dir() && (m.uid() == geteuid() || m.uid() == 0) && m.mode() & 0o022 == 0
    })
}

#[cfg(not(unix))]
fn only_owner_writes(_dir: &Path) -> bool {
    false
}

/// Makes the database (with its `-wal`, `-shm` and `-journal`) and every backup that is already there 0600. An error
/// means one of them may be readable by others: the server must not start. A missing file is fine.
pub fn private_files(db: &Path, backups: &Path, changes: &Path) -> Result<(), String> {
    let mut files = Vec::new();
    for suffix in ["", "-wal", "-shm", "-journal"] {
        let mut name = db.as_os_str().to_owned();
        name.push(suffix);
        files.push(PathBuf::from(name));
    }
    let unreadable = |e| format!("cannot list {}: {e}", backups.display());
    match std::fs::read_dir(backups) {
        Ok(entries) => {
            for entry in entries {
                let entry = entry.map_err(unreadable)?;
                let name = entry.file_name().to_string_lossy().into_owned();
                if is_backup_name(name.strip_suffix(".tmp").unwrap_or(&name)) {
                    files.push(entry.path());
                }
            }
        }
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
        Err(e) => return Err(unreadable(e)),
    }
    // The change log: its folders 0700, its files 0600.
    if let Ok(logs) = std::fs::read_dir(changes) {
        private_dir(changes)
            .map_err(|e| format!("cannot make {} private: {e}", changes.display()))?;
        for log in logs.flatten() {
            let path = log.path();
            if !path.is_dir() {
                continue;
            }
            private_dir(&path)
                .map_err(|e| format!("cannot make {} private: {e}", path.display()))?;
            if let Ok(entries) = std::fs::read_dir(&path) {
                files.extend(entries.flatten().map(|e| e.path()));
            }
        }
    }
    for file in &files {
        private_file(file)
            .map_err(|e| format!("cannot make {} private (0600): {e}", file.display()))?;
    }
    Ok(())
}

/// 0600 unless group and others already have nothing. Only a regular file is touched: a symlink is never followed.
pub(in crate::slices) fn private_file(file: &Path) -> std::io::Result<()> {
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        match std::fs::symlink_metadata(file) {
            Ok(m) if m.is_file() && m.permissions().mode() & 0o077 != 0 => {
                std::fs::set_permissions(file, std::fs::Permissions::from_mode(0o600))?
            }
            Ok(_) => {}
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(e),
        }
    }
    #[cfg(not(unix))]
    let _ = file;
    Ok(())
}

/// Writes `<dir>/workout-<day>.db`, replacing that day's copy. The copy is made under a `.tmp` name and renamed, so a
/// crash never leaves half a backup under the real name.
pub fn backup_once(s: &Store, dir: &Path, day: &str) -> Result<PathBuf, StoreError> {
    copy_once(&s.lock(), dir, day)
}

/// `backup_once` on a connection already locked.
fn copy_once(c: &Connection, dir: &Path, day: &str) -> Result<PathBuf, StoreError> {
    copy_named(c, dir, &format!("workout-{day}.db"))
}

/// A whole copy of the database as `<dir>/<name>`, replacing one there: made under `<name>.tmp` (a stale one removed
/// first) and renamed, 0600, without the database id.
pub(super) fn copy_named(c: &Connection, dir: &Path, name: &str) -> Result<PathBuf, StoreError> {
    let io = |e: std::io::Error| StoreError::Io(e);
    private_or_safe_dir(dir).map_err(|e| io(std::io::Error::other(e)))?;
    let path = dir.join(name);
    let tmp = dir.join(format!("{name}.tmp"));
    // VACUUM INTO refuses an existing file.
    match std::fs::remove_file(&tmp) {
        Err(e) if e.kind() != std::io::ErrorKind::NotFound => return Err(io(e)),
        _ => {}
    }
    let target = tmp.to_str().ok_or_else(|| {
        io(std::io::Error::new(
            std::io::ErrorKind::InvalidInput,
            "backup path is not UTF-8",
        ))
    })?;
    {
        let _w = super::Writable::on(c)?;
        c.execute("VACUUM INTO ?1", [target])?;
    }
    // The copy carries no database id, so every restore of it makes a new one and devices notice.
    // The last close checkpoints, so no `-wal` stays beside the `.tmp`.
    Connection::open(&tmp)?.execute("DELETE FROM meta WHERE key = 'db_id'", [])?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o600)).map_err(io)?;
    }
    std::fs::rename(&tmp, &path).map_err(io)?;
    Ok(path)
}

/// What `backup_if_changed` did.
#[derive(Debug, PartialEq, Eq)]
pub enum Backup {
    Written(PathBuf),
    /// Nothing changed since the newest backup, this file name in the backup directory.
    Skipped {
        newest: String,
    },
    /// Today's copy exists already and stays as it is: the first copy of a day is never replaced (a restart after a
    /// bad change must not overwrite the day's good copy); later changes are in the change log.
    Kept {
        today: String,
    },
}

/// Writes today's copy (`backup_once`) unless today's copy exists already (kept, decided before any digest) or the
/// database holds the same as the newest backup in `dir`, so the copies kept are different states. The newest backup is read without the store lock; the lock is taken only for the
/// digest of the live database and the copy, like the copy alone before. A newest backup that cannot be read counts
/// as changed.
pub fn backup_if_changed(s: &Store, dir: &Path, day: &str) -> Result<Backup, StoreError> {
    let today = format!("workout-{day}.db");
    // A file there that does not read as a copy (half written, not a database) is no good copy to keep: replaced.
    if is_our_copy(&dir.join(&today)) {
        return Ok(Backup::Kept { today });
    }
    let newest = newest_backup(dir);
    let saved = newest
        .as_ref()
        .and_then(|name| backup_digest(&dir.join(name)).ok());
    let c = s.lock();
    if let (Some(newest), Some(saved)) = (newest, saved)
        && content_digest(&c)? == saved
    {
        return Ok(Backup::Skipped { newest });
    }
    Ok(Backup::Written(copy_once(&c, dir, day)?))
}

/// The newest backup's name (the names sort by date), if any can be listed.
fn newest_backup(dir: &Path) -> Option<String> {
    std::fs::read_dir(dir)
        .ok()?
        .filter_map(|e| e.ok()?.file_name().into_string().ok())
        .filter(|name| is_backup_name(name))
        .max()
}

/// A copy opened read-only and immutable: nothing is written beside it (no `-wal`, `-shm`).
pub(in crate::slices) fn open_immutable(path: &Path) -> Result<Connection, StoreError> {
    let path = path.to_str().ok_or_else(|| {
        StoreError::Io(std::io::Error::new(
            std::io::ErrorKind::InvalidInput,
            "backup path is not UTF-8",
        ))
    })?;
    // In a URI, `%` escapes and `?` or `#` end the path.
    let path = path
        .replace('%', "%25")
        .replace('?', "%3f")
        .replace('#', "%23");
    Ok(Connection::open_with_flags(
        format!("file:{path}?immutable=1"),
        OpenFlags::SQLITE_OPEN_READ_ONLY
            | OpenFlags::SQLITE_OPEN_URI
            | OpenFlags::SQLITE_OPEN_NO_MUTEX,
    )?)
}

/// Whether `path` reads as a copy of this server's database (a schema version, a whole digest): not an empty file,
/// another database or junk.
fn is_our_copy(path: &Path) -> bool {
    let Ok(c) = open_immutable(path) else {
        return false;
    };
    let version: i64 = c
        .query_row("PRAGMA user_version", [], |r| r.get(0))
        .unwrap_or(0);
    version >= 1 && content_digest(&c).is_ok()
}

/// The digest of a backup file, opened read-only and immutable: nothing is written beside it (no `-wal`, `-shm`).
fn backup_digest(path: &Path) -> Result<[u8; 32], StoreError> {
    let c = open_immutable(path)?;
    content_digest(&c)
}

/// Bookkeeping, left out of `content_digest`: it changes without the owner doing anything, and a restore that brings
/// it back gains nothing. `web_sessions`: web logins, logouts and the purge of expired sessions (a restore signs
/// nobody in that matters). `devices.last_seen_ms`: set on every device request. `ha_options.updated_at_ms`: moves
/// when a device sends the same options again (the options themselves, `body`, count). `mcp_tokens.last_used_ms`: set
/// on every MCP call. The `meta` row `db_id` is
/// left out too: a backup copy holds none. These are also the only writes `Locked::bookkeeping` allows.
pub const BOOKKEEPING_TABLES: &[&str] = &["web_sessions"];
/// Left out of the digest but not bookkeeping: `change_log_state`, the change log's place, which only `db` moves (in
/// the same transaction as a logged write). `Locked::bookkeeping` refuses it.
pub const DIGEST_ONLY_TABLES: &[&str] = &["change_log_state"];
pub const BOOKKEEPING_COLUMNS: &[(&str, &str)] = &[
    ("devices", "last_seen_ms"),
    ("ha_options", "updated_at_ms"),
    ("mcp_tokens", "last_used_ms"),
];

/// A digest of what a restore of the database would bring back that matters: the schema version, then every table
/// by name with its columns and its rows in primary key order, less the bookkeeping above. The same for the live
/// database and its copy, whatever their pages look like.
/// The content digest of a store (bookkeeping left out): equal content, equal digest.
pub(in crate::slices) fn store_digest(s: &Store) -> Result<[u8; 32], StoreError> {
    content_digest(&s.lock())
}

fn content_digest(c: &Connection) -> Result<[u8; 32], StoreError> {
    let mut h = Sha256::new();
    let field = |h: &mut Sha256, tag: u8, bytes: &[u8]| {
        h.update([tag]);
        h.update((bytes.len() as u64).to_le_bytes());
        h.update(bytes);
    };
    let version: i64 = c.query_row("PRAGMA user_version", [], |r| r.get(0))?;
    field(&mut h, b'v', &version.to_le_bytes());
    let tables: Vec<String> = c
        .prepare(
            "SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%' \
             ORDER BY name",
        )?
        .query_map([], |r| r.get(0))?
        .collect::<Result<_, _>>()?;
    for table in tables.iter().filter(|t| {
        !BOOKKEEPING_TABLES.contains(&t.as_str()) && !DIGEST_ONLY_TABLES.contains(&t.as_str())
    }) {
        field(&mut h, b't', table.as_bytes());
        // (name, place in the primary key or 0), in column order.
        let columns: Vec<(String, i64)> = c
            .prepare("SELECT name, pk FROM pragma_table_info(?1) ORDER BY cid")?
            .query_map([table], |r| {
                Ok((r.get::<_, String>(0)?, r.get::<_, i64>(1)?))
            })?
            .collect::<Result<Vec<_>, _>>()?
            .into_iter()
            .filter(|(name, _)| !BOOKKEEPING_COLUMNS.contains(&(table.as_str(), name.as_str())))
            .collect();
        for (name, _) in &columns {
            field(&mut h, b'c', name.as_bytes());
        }
        let mut keys: Vec<&(String, i64)> = columns.iter().filter(|(_, pk)| *pk > 0).collect();
        keys.sort_by_key(|(_, pk)| *pk);
        let order = if keys.is_empty() {
            columns.iter().collect()
        } else {
            keys
        };
        let list = |cols: &[&(String, i64)]| {
            cols.iter()
                .map(|(name, _)| quoted(name))
                .collect::<Vec<_>>()
                .join(", ")
        };
        let all: Vec<&(String, i64)> = columns.iter().collect();
        let skip_db_id = if table == "meta" {
            " WHERE key <> 'db_id'"
        } else {
            ""
        };
        let sql = format!(
            "SELECT {} FROM {}{skip_db_id} ORDER BY {}",
            list(&all),
            quoted(table),
            list(&order)
        );
        let mut st = c.prepare(&sql)?;
        let mut rows = st.query([])?;
        while let Some(row) = rows.next()? {
            field(&mut h, b'r', &[]);
            for i in 0..columns.len() {
                match row.get_ref(i)? {
                    ValueRef::Null => field(&mut h, b'n', &[]),
                    ValueRef::Integer(n) => field(&mut h, b'i', &n.to_le_bytes()),
                    ValueRef::Real(x) => field(&mut h, b'f', &x.to_bits().to_le_bytes()),
                    ValueRef::Text(t) => field(&mut h, b's', t),
                    ValueRef::Blob(b) => field(&mut h, b'b', b),
                }
            }
        }
    }
    Ok(h.finalize().into())
}

/// An SQL identifier in double quotes.
fn quoted(name: &str) -> String {
    format!("\"{}\"", name.replace('"', "\"\""))
}

/// True for exactly `workout-YYYY-MM-DD.db`.
fn is_backup_name(name: &str) -> bool {
    name.strip_prefix("workout-")
        .and_then(|n| n.strip_suffix(".db"))
        .is_some_and(|day| Day::parse(day).is_some())
}

/// Removes the oldest backups beyond `keep`; every other file stays. Returns how many it removed.
pub fn prune(dir: &Path, keep: usize) -> std::io::Result<usize> {
    let mut names = Vec::new();
    for entry in std::fs::read_dir(dir)? {
        if let Ok(name) = entry?.file_name().into_string()
            && is_backup_name(&name)
        {
            names.push(name);
        }
    }
    names.sort();
    let extra = names.len().saturating_sub(keep);
    for name in &names[..extra] {
        std::fs::remove_file(dir.join(name))?;
    }
    Ok(extra)
}
