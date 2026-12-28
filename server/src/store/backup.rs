//! The daily copy of the database (R34, R44) and the private directories it and the database live in.

use crate::error::StoreError;
use crate::stats::days::Day;
use rusqlite::Connection;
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
fn only_owner_writes(dir: &Path) -> bool {
    use std::os::unix::fs::MetadataExt;
    unsafe extern "C" {
        /// POSIX `geteuid(2)`; declared here because std has no call for it. It cannot fail.
        safe fn geteuid() -> u32;
    }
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
pub fn private_files(db: &Path, backups: &Path) -> Result<(), String> {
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
    for file in &files {
        private_file(file)
            .map_err(|e| format!("cannot make {} private (0600): {e}", file.display()))?;
    }
    Ok(())
}

/// 0600 unless group and others already have nothing. Only a regular file is touched: a symlink is never followed.
pub(crate) fn private_file(file: &Path) -> std::io::Result<()> {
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
pub fn backup_once(c: &Connection, dir: &Path, day: &str) -> Result<PathBuf, StoreError> {
    let io = |e: std::io::Error| StoreError::Io(e);
    private_or_safe_dir(dir).map_err(|e| io(std::io::Error::other(e)))?;
    let path = dir.join(format!("workout-{day}.db"));
    let tmp = dir.join(format!("workout-{day}.db.tmp"));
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
    c.execute("VACUUM INTO ?1", [target])?;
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
