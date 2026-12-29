//! Seed data: the owner's exercises, Routines A and B, the rotation, the settings and the dumbbell equipment (R17, R18).

use crate::protocol::Record;
use crate::slices::db::StoreError;
use crate::slices::records::store::apply_records;
use rusqlite::Connection;
use serde::Deserialize;

pub const SEED_JSON: &str = include_str!("../../../../protocol/seed.json");

#[derive(Deserialize)]
struct SeedFile {
    records: Vec<Record>,
}

/// The records of `protocol/seed.json`. The file is compiled in; a malformed one is a build bug.
pub fn seed_records() -> Vec<Record> {
    serde_json::from_str::<SeedFile>(SEED_JSON)
        .expect("protocol/seed.json is valid")
        .records
}

/// Applies the seed on every start, so records added to it later reach old databases. A seed version has the seed
/// writer and its seed revision as its time (0, then one more per change of the seed record), so a stored edit or hide
/// always wins, a newer revision replaces an older one, and an unchanged record is a tie: nothing comes back and no
/// change number moves. Returns how many records were stored.
pub fn ensure_seeded(c: &mut Connection, now_ms: i64) -> Result<usize, StoreError> {
    let (stored, _) = apply_records(c, &seed_records(), now_ms)?;
    Ok(stored)
}
