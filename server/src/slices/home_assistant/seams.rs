//! Test seams of `home_assistant` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{HaState, store};
use crate::slices::db::StoreError;

/// Stores an options body as given, unchecked (a body that does not parse, say).
pub fn put_options_body_now(ha: &HaState, body: &str, now_ms: i64) -> Result<(), StoreError> {
    store::put(&ha.db.lock(), body, now_ms)
}
