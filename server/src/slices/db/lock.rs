//! The server lock (GLOSSARY "Server lock"): `<data>/workoutd.lock`, held by the serving process for its whole life,
//! so a restore or a downgrade never runs under a running server. The kernel lets it go when the process ends, so a
//! crash leaves no stale lock.

use std::fs::{File, TryLockError};
use std::path::Path;

/// Held while it lives; dropping it lets the lock go.
#[derive(Debug)]
pub struct ServerLock {
    _file: File,
}

#[derive(Debug)]
pub enum LockError {
    /// Another process holds the lock: the server is running.
    Running,
    Io(std::io::Error),
}

impl std::fmt::Display for LockError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            LockError::Running => write!(f, "the server is running: stop it first"),
            LockError::Io(e) => write!(f, "cannot take the server lock: {e}"),
        }
    }
}

impl std::error::Error for LockError {}

pub const LOCK_FILE: &str = "workoutd.lock";

impl ServerLock {
    /// Takes `<data_dir>/workoutd.lock` (0600, made when absent) without waiting.
    pub fn take(data_dir: &Path) -> Result<ServerLock, LockError> {
        let mut options = std::fs::OpenOptions::new();
        options.create(true).truncate(false).write(true);
        #[cfg(unix)]
        {
            use std::os::unix::fs::OpenOptionsExt;
            options.mode(0o600);
        }
        let file = options
            .open(data_dir.join(LOCK_FILE))
            .map_err(LockError::Io)?;
        match file.try_lock() {
            Ok(()) => Ok(ServerLock { _file: file }),
            Err(TryLockError::WouldBlock) => Err(LockError::Running),
            Err(TryLockError::Error(e)) => Err(LockError::Io(e)),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp_dir(name: &str) -> std::path::PathBuf {
        let dir = std::env::temp_dir().join(format!(
            "workoutd-lock-{name}-{}-{}",
            std::process::id(),
            crate::ids::random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn a_second_take_is_refused_while_the_first_lives() {
        let dir = temp_dir("second");
        let first = ServerLock::take(&dir).unwrap();
        assert!(matches!(ServerLock::take(&dir), Err(LockError::Running)));
        drop(first);
        assert!(ServerLock::take(&dir).is_ok());
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[cfg(unix)]
    #[test]
    fn the_lock_file_is_0600() {
        use std::os::unix::fs::PermissionsExt;
        let dir = temp_dir("mode");
        let _lock = ServerLock::take(&dir).unwrap();
        let mode = std::fs::metadata(dir.join(LOCK_FILE))
            .unwrap()
            .permissions()
            .mode();
        assert_eq!(mode & 0o777, 0o600);
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
