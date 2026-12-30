//! Test seams of `pictures` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{Pictures, store};
use crate::slices::db::StoreError;

/// Stores bytes at once, with no marker, credential or size check: `(id, is_new)`.
pub fn put_now(p: &Pictures, bytes: &[u8]) -> Result<(String, bool), StoreError> {
    let now = p.clock.now_ms();
    p.db.lock().write(now, |tx| {
        let (id, added) = store::put(tx, bytes, now)?;
        let changes = if added {
            vec![super::added_change(&id, bytes, now, "test".into())]
        } else {
            Vec::new()
        };
        Ok::<_, StoreError>(((id, added), changes))
    })
}

/// The size of all stored pictures together.
pub fn total_bytes(p: &Pictures) -> Result<i64, StoreError> {
    store::total_bytes(&p.db.lock())
}
