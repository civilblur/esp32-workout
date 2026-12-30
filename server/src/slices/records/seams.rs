//! Test seams of `records` (spec "Test seams"): what the integration tests need and no adapter may do. Nothing in
//! `src/` uses them (boundary rule 6).

use super::{Records, model, seed, store};
use crate::protocol::{Invalid, PushRequest, Record, WebWriteRequest};
use crate::slices::db::StoreError;

/// Stores record versions by the conflict rule alone (no shape check, no writer rule), as the seed does: `(stored,
/// kept)`. The changes channel is told, as after every write.
pub fn apply_versions(r: &Records, records: &[Record]) -> Result<(usize, usize), StoreError> {
    let now = r.clock.now_ms();
    let mut conn = r.db.lock();
    let out = conn.write(now, |tx| {
        let (stored, kept) = store::apply_records_in(tx, records, now)?;
        let n = stored.len();
        Ok::<_, StoreError>((
            (n, kept),
            super::versions_change(stored, "test".into(), now),
        ))
    })?;
    r.tell_changes(&conn);
    Ok(out)
}

/// The shape checks of a pushed batch, alone.
pub fn validate_push(req: &PushRequest) -> Result<(), Invalid> {
    model::validate_push(req)
}

/// The shape checks of a web write, alone.
pub fn validate_web(req: &WebWriteRequest) -> Result<(), Invalid> {
    model::validate_web(&req.records)
}

/// The records of `protocol/seed.json`.
pub fn seed_records() -> Vec<Record> {
    seed::seed_records()
}
