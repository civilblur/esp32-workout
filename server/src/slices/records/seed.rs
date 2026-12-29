//! Seed data: the owner's exercises, Routines A and B, the rotation, the settings and the dumbbell equipment (R17, R18).

use crate::protocol::Record;
use serde::Deserialize;

const SEED_JSON: &str = include_str!("../../../../protocol/seed.json");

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
