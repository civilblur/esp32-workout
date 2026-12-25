//! Wire types of the sync protocol and the validation of a pushed batch (R5, R10).
//! The contract is written out in `protocol/README.md`.

use crate::conflict::Version;
use crate::ids::{SEED_WRITER, is_id};
use serde::{Deserialize, Serialize};
use serde_json::Value;

pub const MAX_BATCH: usize = 100;
pub const MAX_DATA_BYTES: usize = 16_384;
pub const MAX_BODY_BYTES: usize = 1_048_576;
pub const FUTURE_MS: i64 = 300_000;
pub const PULL_DEFAULT: usize = 200;
pub const PULL_MAX: usize = 500;
pub const MAX_HA_OPTIONS_BYTES: usize = 262_144;

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Record {
    pub id: String,
    pub kind: String,
    pub changed_at_ms: i64,
    pub approx: bool,
    pub writer: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub seq: Option<i64>,
    pub hidden: bool,
    pub data: Value,
}

impl Record {
    pub fn version(&self) -> Version<'_> {
        Version {
            changed_at_ms: self.changed_at_ms,
            approx: self.approx,
            writer: &self.writer,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PushRequest {
    pub writer: String,
    pub sent_at_ms: i64,
    pub records: Vec<Record>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PushResponse {
    pub acked_seq: i64,
    pub stored: usize,
    pub kept: usize,
    pub future: usize,
    pub server_time_ms: i64,
    pub db_id: String,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PulledRecord {
    #[serde(flatten)]
    pub record: Record,
    pub change_no: i64,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ChangesResponse {
    pub records: Vec<PulledRecord>,
    pub next: i64,
    pub more: bool,
    pub db_id: String,
}

/// The first fault found in a pushed batch.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Invalid {
    pub status: u16,
    pub code: &'static str,
    pub index: Option<usize>,
    pub detail: String,
}

impl Invalid {
    fn batch(status: u16, code: &'static str, detail: &str) -> Invalid {
        Invalid {
            status,
            code,
            index: None,
            detail: detail.to_string(),
        }
    }

    fn record(index: usize, code: &'static str, detail: &str) -> Invalid {
        Invalid {
            status: 422,
            code,
            index: Some(index),
            detail: detail.to_string(),
        }
    }
}

fn is_kind(s: &str) -> bool {
    (1..=32).contains(&s.len()) && s.bytes().all(|b| b.is_ascii_lowercase() || b == b'_')
}

impl PushRequest {
    /// Checks in order: record count, batch writer, then each record in index order
    /// (id, kind, time, writer, seq, seq order, data); the first fault is returned.
    pub fn validate(&self) -> Result<(), Invalid> {
        if self.records.len() > MAX_BATCH {
            return Err(Invalid::batch(
                413,
                "batch_too_large",
                "more than 100 records",
            ));
        }
        if self.records.is_empty() {
            return Err(Invalid::batch(422, "empty_batch", "no records"));
        }
        if !is_id(&self.writer) || self.writer == SEED_WRITER {
            return Err(Invalid::batch(
                422,
                "bad_writer",
                "writer is not a usable id",
            ));
        }
        let mut last_seq = 0;
        for (i, r) in self.records.iter().enumerate() {
            if !is_id(&r.id) {
                return Err(Invalid::record(i, "bad_id", "id is not 32 lowercase hex"));
            }
            if !is_kind(&r.kind) {
                return Err(Invalid::record(i, "bad_kind", "kind is not [a-z_]{1,32}"));
            }
            if r.changed_at_ms < 0 {
                return Err(Invalid::record(i, "bad_time", "changed_at_ms is negative"));
            }
            if r.writer != self.writer {
                return Err(Invalid::record(
                    i,
                    "writer_mismatch",
                    "record writer differs from the batch writer",
                ));
            }
            let seq = match r.seq {
                Some(s) if s > 0 => s,
                _ => {
                    return Err(Invalid::record(
                        i,
                        "bad_seq",
                        "seq is missing or not positive",
                    ));
                }
            };
            if seq <= last_seq {
                return Err(Invalid::record(
                    i,
                    "seq_order",
                    "seq does not strictly increase",
                ));
            }
            last_seq = seq;
            if !r.data.is_object() {
                return Err(Invalid::record(i, "bad_data", "data is not an object"));
            }
            if r.data.to_string().len() > MAX_DATA_BYTES {
                return Err(Invalid::record(i, "data_too_large", "data is over 16 KiB"));
            }
        }
        Ok(())
    }
}
