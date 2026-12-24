//! The daily copy of the database (R34, R44).

use crate::error::StoreError;
use crate::stats::days::Day;
use rusqlite::Connection;
use std::path::{Path, PathBuf};

/// Writes `<dir>/workout-<day>.db`, replacing that day's copy. The copy is made under a `.tmp` name and renamed, so a
/// crash never leaves half a backup under the real name.
pub fn backup_once(c: &Connection, dir: &Path, day: &str) -> Result<PathBuf, StoreError> {
    let io = |e: std::io::Error| StoreError::Io(e);
    std::fs::create_dir_all(dir).map_err(io)?;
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
