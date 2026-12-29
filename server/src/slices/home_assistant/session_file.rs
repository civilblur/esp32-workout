//! `<data>/home-assistant.json` (0600): the tokens of the web Home Assistant login. It is outside the database, so a
//! backup or a restore never carries or brings back a session.

use crate::slices::db::StoreError;
use crate::slices::db::backup::{private_file, private_or_safe_dir};
use crate::slices::home_assistant::secret::Secret;
use serde::{Deserialize, Serialize};
use std::io::{ErrorKind, Write};
use std::path::Path;

const NAME: &str = "home-assistant.json";
const TMP_NAME: &str = "home-assistant.json.tmp";

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct HaSessionFile {
    pub url: String,
    pub username: String,
    pub access_token: Secret,
    pub refresh_token: Secret,
    pub expires_at_ms: i64,
    /// Which login made it. A file from before this field reads as `Env`: until then, with the env login set, the
    /// file was always the env login's (and without it, which one made it doesn't matter).
    #[serde(default)]
    pub made_by: MadeBy,
}

/// Which login made the session file (GLOSSARY "Web Home Assistant login"): typed in the web app, or the env login
/// from the server's settings. A web login wins over the env login while its file is kept.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum MadeBy {
    #[default]
    Env,
    Web,
}

impl MadeBy {
    pub fn as_str(self) -> &'static str {
        match self {
            MadeBy::Env => "env",
            MadeBy::Web => "web",
        }
    }
}

/// `None` when there is no file. A file that is not a session is an error.
pub fn read(data_dir: &Path) -> Result<Option<HaSessionFile>, StoreError> {
    let path = data_dir.join(NAME);
    private_file(&path).map_err(StoreError::Io)?;
    let bytes = match std::fs::read(path) {
        Ok(bytes) => bytes,
        Err(e) if e.kind() == ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(StoreError::Io(e)),
    };
    // Only the position: serde's message can quote the file, and the file holds tokens.
    serde_json::from_slice(&bytes).map(Some).map_err(|e| {
        StoreError::Internal(format!(
            "{NAME} is not a session file (line {}, column {})",
            e.line(),
            e.column()
        ))
    })
}

/// Replaces the file through a temporary one, so a crash leaves the old session or the new one. The temporary name
/// is fixed, so writes and erases must not overlap: the server makes them under `HaState`'s one file lock.
pub fn write(data_dir: &Path, s: &HaSessionFile) -> Result<(), StoreError> {
    private_or_safe_dir(data_dir).map_err(|e| StoreError::Io(std::io::Error::other(e)))?;
    let tmp = data_dir.join(TMP_NAME);
    // A leftover may have any mode; the new one is made 0600 before the first token goes in.
    remove(&tmp)?;
    let mut options = std::fs::OpenOptions::new();
    options.write(true).create_new(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        options.mode(0o600);
    }
    let json = serde_json::to_vec(s).map_err(|e| StoreError::Internal(e.to_string()))?;
    let mut file = options.open(&tmp).map_err(StoreError::Io)?;
    file.write_all(&json).map_err(StoreError::Io)?;
    file.sync_all().map_err(StoreError::Io)?;
    std::fs::rename(&tmp, data_dir.join(NAME)).map_err(StoreError::Io)
}

/// Removes the file and a leftover temporary one; a missing file is fine. Under the same lock as `write`.
pub fn erase(data_dir: &Path) -> Result<(), StoreError> {
    remove(&data_dir.join(TMP_NAME))?;
    remove(&data_dir.join(NAME))
}

fn remove(path: &Path) -> Result<(), StoreError> {
    match std::fs::remove_file(path) {
        Err(e) if e.kind() != ErrorKind::NotFound => Err(StoreError::Io(e)),
        _ => Ok(()),
    }
}
