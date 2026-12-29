//! Wire types of the sync protocol and the validation of a pushed batch (R5, R10).
//! The contract is written out in `protocol/README.md`.

use crate::ids::{SEED_WRITER, is_id};
use crate::slices::records::conflict::Version;
use serde::{Deserialize, Serialize};
use serde_json::Value;

pub const MAX_BATCH: usize = 100;
pub const MAX_DATA_BYTES: usize = 16_384;
pub const MAX_BODY_BYTES: usize = 1_048_576;
pub const FUTURE_MS: i64 = 300_000;
pub const PULL_DEFAULT: usize = 200;
pub const PULL_MAX: usize = 500;
pub const MAX_HA_OPTIONS_BYTES: usize = 262_144;
/// One uploaded picture, and all of them together.
pub const MAX_PICTURE_BYTES: usize = 262_144;
pub const MAX_PICTURES_BYTES: i64 = 67_108_864;
/// How deep a web write's `data` may nest (`data_depth`).
pub const MAX_DATA_DEPTH: usize = 16;
/// An exercise's how-to (`data.how`), in UTF-8 bytes, as the web app and the device count text.
pub const MAX_HOW_BYTES: usize = 600;
/// The most a set logged on the web may weigh, and the most reps it may have (the board's limits).
pub const MAX_SET_WEIGHT_G: u64 = 500_000;
pub const MAX_SET_REPS: u64 = 100;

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

/// One record version the web app sends (W6). The server sets writer, time and approx itself.
#[derive(Debug, Clone, Deserialize)]
pub struct WebWrite {
    pub id: String,
    pub kind: String,
    pub hidden: bool,
    pub data: Value,
    /// The `change_no` the page read; 0 for a new record.
    pub base_change_no: i64,
}

#[derive(Debug, Clone, Deserialize)]
pub struct WebWriteRequest {
    pub records: Vec<WebWrite>,
}

/// The stored versions of a web write, with their change numbers.
#[derive(Debug, Clone, Serialize)]
pub struct WebWriteResponse {
    pub records: Vec<PulledRecord>,
    pub db_id: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct PictureResponse {
    pub picture_id: String,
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

/// How deep a JSON value nests: an object or array is 1 + its deepest child; a scalar is 0.
pub fn data_depth(v: &Value) -> usize {
    match v {
        Value::Object(m) => 1 + m.values().map(data_depth).max().unwrap_or(0),
        Value::Array(a) => 1 + a.iter().map(data_depth).max().unwrap_or(0),
        _ => 0,
    }
}

impl WebWriteRequest {
    /// Checks in order: record count, then each record in index order (id, kind, data, data size,
    /// data depth, an exercise's how-to, a new set's numbers, base, an id earlier in the batch); the first
    /// fault is returned.
    pub fn validate(&self) -> Result<(), Invalid> {
        if self.records.is_empty() {
            return Err(Invalid::batch(422, "empty_batch", "no records"));
        }
        if self.records.len() > MAX_BATCH {
            return Err(Invalid::batch(
                413,
                "batch_too_large",
                "more than 100 records",
            ));
        }
        for (i, r) in self.records.iter().enumerate() {
            if !is_id(&r.id) {
                return Err(Invalid::record(i, "bad_id", "id is not 32 lowercase hex"));
            }
            if !is_kind(&r.kind) {
                return Err(Invalid::record(i, "bad_kind", "kind is not [a-z_]{1,32}"));
            }
            if !r.data.is_object() {
                return Err(Invalid::record(i, "bad_data", "data is not an object"));
            }
            if r.data.to_string().len() > MAX_DATA_BYTES {
                return Err(Invalid::record(i, "data_too_large", "data is over 16 KiB"));
            }
            if data_depth(&r.data) > MAX_DATA_DEPTH {
                return Err(Invalid::record(
                    i,
                    "data_too_deep",
                    "data nests more than 16 deep",
                ));
            }
            if r.kind == "exercise" && !is_how(r.data.get("how")) {
                return Err(Invalid::record(
                    i,
                    "bad_how",
                    "how is not text of at most 600 bytes",
                ));
            }
            // A stored set's data can't change on the web, and a device may have stored any numbers (R8).
            if r.kind == "set" && r.base_change_no == 0 && !is_set_in_range(&r.data) {
                return Err(Invalid::record(
                    i,
                    "bad_set",
                    "weight_g or reps is not a whole number in range",
                ));
            }
            if r.base_change_no < 0 {
                return Err(Invalid::record(i, "bad_base", "base_change_no is negative"));
            }
            if self.records[..i].iter().any(|e| e.id == r.id) {
                return Err(Invalid::record(
                    i,
                    "duplicate_id",
                    "the id is earlier in the batch",
                ));
            }
        }
        Ok(())
    }
}

/// An exercise's `how`: absent, null, or text of at most `MAX_HOW_BYTES`.
fn is_how(how: Option<&Value>) -> bool {
    match how {
        None | Some(Value::Null) => true,
        Some(Value::String(text)) => text.len() <= MAX_HOW_BYTES,
        Some(_) => false,
    }
}

/// A set's `weight_g` and `reps`: whole numbers from 0 to their maximum.
fn is_set_in_range(data: &Value) -> bool {
    let is_up_to = |key: &str, max: u64| {
        data.get(key)
            .and_then(Value::as_u64)
            .is_some_and(|n| n <= max)
    };
    is_up_to("weight_g", MAX_SET_WEIGHT_G) && is_up_to("reps", MAX_SET_REPS)
}
