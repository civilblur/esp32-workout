//! The pure rules of the records owner: the shape checks of a pushed batch and of a web write (R5, R10, W6).

use crate::ids::{SEED_WRITER, is_id};
use crate::protocol::{
    Invalid, MAX_BATCH, MAX_DATA_BYTES, MAX_DATA_DEPTH, MAX_HOW_BYTES, MAX_SET_REPS,
    MAX_SET_WEIGHT_G, PushRequest, WebWrite,
};
use serde_json::Value;

fn batch_fault(status: u16, code: &'static str, detail: &str) -> Invalid {
    Invalid {
        status,
        code,
        index: None,
        detail: detail.to_string(),
    }
}

fn record_fault(index: usize, code: &'static str, detail: &str) -> Invalid {
    Invalid {
        status: 422,
        code,
        index: Some(index),
        detail: detail.to_string(),
    }
}

fn is_kind(s: &str) -> bool {
    (1..=32).contains(&s.len()) && s.bytes().all(|b| b.is_ascii_lowercase() || b == b'_')
}

/// Checks a pushed batch in order: record count, batch writer, then each record in index order
/// (id, kind, time, writer, seq, seq order, data); the first fault is returned.
pub(super) fn validate_push(req: &PushRequest) -> Result<(), Invalid> {
    if req.records.len() > MAX_BATCH {
        return Err(batch_fault(413, "batch_too_large", "more than 100 records"));
    }
    if req.records.is_empty() {
        return Err(batch_fault(422, "empty_batch", "no records"));
    }
    if !is_id(&req.writer) || req.writer == SEED_WRITER {
        return Err(batch_fault(422, "bad_writer", "writer is not a usable id"));
    }
    let mut last_seq = 0;
    for (i, r) in req.records.iter().enumerate() {
        if !is_id(&r.id) {
            return Err(record_fault(i, "bad_id", "id is not 32 lowercase hex"));
        }
        if !is_kind(&r.kind) {
            return Err(record_fault(i, "bad_kind", "kind is not [a-z_]{1,32}"));
        }
        if r.changed_at_ms < 0 {
            return Err(record_fault(i, "bad_time", "changed_at_ms is negative"));
        }
        if r.writer != req.writer {
            return Err(record_fault(
                i,
                "writer_mismatch",
                "record writer differs from the batch writer",
            ));
        }
        let seq = match r.seq {
            Some(s) if s > 0 => s,
            _ => {
                return Err(record_fault(i, "bad_seq", "seq is missing or not positive"));
            }
        };
        if seq <= last_seq {
            return Err(record_fault(
                i,
                "seq_order",
                "seq does not strictly increase",
            ));
        }
        last_seq = seq;
        if !r.data.is_object() {
            return Err(record_fault(i, "bad_data", "data is not an object"));
        }
        if r.data.to_string().len() > MAX_DATA_BYTES {
            return Err(record_fault(i, "data_too_large", "data is over 16 KiB"));
        }
    }
    Ok(())
}

/// How deep a JSON value nests: an object or array is 1 + its deepest child; a scalar is 0.
pub fn data_depth(v: &Value) -> usize {
    match v {
        Value::Object(m) => 1 + m.values().map(data_depth).max().unwrap_or(0),
        Value::Array(a) => 1 + a.iter().map(data_depth).max().unwrap_or(0),
        _ => 0,
    }
}

/// Checks a web batch in order: record count, then each record in index order (id, kind, data, data size,
/// data depth, an exercise's how-to, a new set's numbers, base, an id earlier in the batch); the first
/// fault is returned.
pub(super) fn validate_web(writes: &[WebWrite]) -> Result<(), Invalid> {
    if writes.is_empty() {
        return Err(batch_fault(422, "empty_batch", "no records"));
    }
    if writes.len() > MAX_BATCH {
        return Err(batch_fault(413, "batch_too_large", "more than 100 records"));
    }
    for (i, r) in writes.iter().enumerate() {
        if !is_id(&r.id) {
            return Err(record_fault(i, "bad_id", "id is not 32 lowercase hex"));
        }
        if !is_kind(&r.kind) {
            return Err(record_fault(i, "bad_kind", "kind is not [a-z_]{1,32}"));
        }
        if !r.data.is_object() {
            return Err(record_fault(i, "bad_data", "data is not an object"));
        }
        if r.data.to_string().len() > MAX_DATA_BYTES {
            return Err(record_fault(i, "data_too_large", "data is over 16 KiB"));
        }
        if data_depth(&r.data) > MAX_DATA_DEPTH {
            return Err(record_fault(
                i,
                "data_too_deep",
                "data nests more than 16 deep",
            ));
        }
        if r.kind == "exercise" && !is_how(r.data.get("how")) {
            return Err(record_fault(
                i,
                "bad_how",
                "how is not text of at most 600 bytes",
            ));
        }
        // A stored set's data can't change on the web, and a device may have stored any numbers (R8).
        if r.kind == "set" && r.base_change_no == 0 && !is_set_in_range(&r.data) {
            return Err(record_fault(
                i,
                "bad_set",
                "weight_g or reps is not a whole number in range",
            ));
        }
        if r.base_change_no < 0 {
            return Err(record_fault(i, "bad_base", "base_change_no is negative"));
        }
        if writes[..i].iter().any(|e| e.id == r.id) {
            return Err(record_fault(
                i,
                "duplicate_id",
                "the id is earlier in the batch",
            ));
        }
    }
    Ok(())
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
