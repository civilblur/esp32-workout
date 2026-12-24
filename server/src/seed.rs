//! Seed data: the owner's exercises, Routines A and B, the rotation and the settings (R17, R18).

use crate::error::StoreError;
use crate::protocol::Record;
use crate::store::records::apply_records_in;
use crate::store::{meta_get, meta_set};
use rusqlite::Connection;
use serde::Deserialize;

pub const SEED_JSON: &str = include_str!("../../protocol/seed.json");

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

/// Enters the seed once per database: the records and `meta.seeded` commit together.
/// Returns true when it seeded now.
pub fn ensure_seeded(c: &mut Connection, now_ms: i64) -> Result<bool, StoreError> {
    let tx = c.transaction()?;
    if meta_get(&tx, "seeded")?.is_some() {
        return Ok(false);
    }
    apply_records_in(&tx, &seed_records(), now_ms)?;
    meta_set(&tx, "seeded", "1")?;
    tx.commit()?;
    Ok(true)
}
