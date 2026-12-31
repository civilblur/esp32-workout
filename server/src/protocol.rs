//! Wire types and limits of the sync protocol (R5, R10); `slices::records` checks them.
//! The contract is written out in `protocol/README.md`.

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
/// How deep a pushed or web-written record's `data` may nest (`data_depth`).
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
    /// The server's newest change number after the commit (the board's confirmed change number).
    pub change_no: i64,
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
    /// The top-level data key of a content fault (`bad_text`, `bad_value`); sent as `field`.
    pub field: Option<String>,
}
