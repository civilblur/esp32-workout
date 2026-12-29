//! Test seams of `home_assistant` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{HaState, store};

/// The session file at once, without `HaState`'s rules (the web-session check, the env login against a web login,
/// the file lock): for tests that set up or look at `<data>/home-assistant.json`.
pub use super::session_file::{
    erase as erase_session_file, read as read_session_file, write as write_session_file,
};
use crate::slices::db::StoreError;

/// Stores an options body as given, unchecked (a body that does not parse, say).
pub fn put_options_body_now(ha: &HaState, body: &str, now_ms: i64) -> Result<(), StoreError> {
    store::put(&ha.db.lock(), body, now_ms)
}
