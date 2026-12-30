//! The record store: applying a batch, server change numbers, pull pages (R9, R11–R14, R50). The only file that
//! names the `records` table.

use super::conflict::{Version, wins};
use crate::protocol::{FUTURE_MS, PulledRecord, PushRequest, Record, WebWrite};
use crate::slices::db::StoreError;
use rusqlite::{Connection, OptionalExtension, Row, Transaction, params};
use serde_json::Value;

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct PushOutcome {
    pub acked_seq: i64,
    pub stored: usize,
    pub kept: usize,
    pub future: usize,
}

#[derive(Debug, Clone, PartialEq)]
pub(super) struct ChangesPage {
    pub records: Vec<PulledRecord>,
    pub next: i64,
    pub more: bool,
}

const COLS: &str = "id, kind, changed_at_ms, approx, writer, seq, hidden, data, change_no";

fn row_to_pulled(r: &Row) -> rusqlite::Result<PulledRecord> {
    let data: String = r.get(7)?;
    let data: Value = serde_json::from_str(&data).map_err(|e| {
        rusqlite::Error::FromSqlConversionFailure(7, rusqlite::types::Type::Text, Box::new(e))
    })?;
    Ok(PulledRecord {
        record: Record {
            id: r.get(0)?,
            kind: r.get(1)?,
            changed_at_ms: r.get(2)?,
            approx: r.get::<_, i64>(3)? != 0,
            writer: r.get(4)?,
            // seq belongs to the pushing device's outbox; a pulled record never carries it.
            seq: None,
            hidden: r.get::<_, i64>(6)? != 0,
            data,
        },
        change_no: r.get(8)?,
    })
}

fn same_content(a: &Record, b: &Record) -> bool {
    a.kind == b.kind
        && a.changed_at_ms == b.changed_at_ms
        && a.approx == b.approx
        && a.writer == b.writer
        && a.hidden == b.hidden
        && a.data == b.data
}

/// Applies one record inside `tx`; returns true when it was stored (R13).
fn apply_one(tx: &Transaction, r: &Record, now_ms: i64) -> Result<bool, StoreError> {
    let stored = get(tx, &r.id)?;
    let data = serde_json::to_string(&r.data)
        .map_err(|e| StoreError::Migration(format!("data not serializable: {e}")))?;
    match stored {
        None => {
            let next = max_change_no(tx)? + 1;
            tx.execute(
                "INSERT INTO records (id, kind, changed_at_ms, approx, writer, seq, hidden, data, \
                 change_no, received_at_ms) VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10)",
                params![
                    r.id,
                    r.kind,
                    r.changed_at_ms,
                    r.approx,
                    r.writer,
                    r.seq,
                    r.hidden,
                    data,
                    next,
                    now_ms
                ],
            )?;
            Ok(true)
        }
        Some(old) => {
            if !wins(&Version::of(r), &Version::of(&old.record)) || same_content(r, &old.record) {
                return Ok(false);
            }
            let next = max_change_no(tx)? + 1;
            tx.execute(
                "UPDATE records SET kind=?2, changed_at_ms=?3, approx=?4, writer=?5, seq=?6, hidden=?7, \
                 data=?8, change_no=?9, received_at_ms=?10 WHERE id=?1",
                params![
                    r.id,
                    r.kind,
                    r.changed_at_ms,
                    r.approx,
                    r.writer,
                    r.seq,
                    r.hidden,
                    data,
                    next,
                    now_ms
                ],
            )?;
            Ok(true)
        }
    }
}

/// Applies a validated batch in one transaction (R10, R50). Nothing is stored unless all of it is.
pub(super) fn apply_batch(
    c: &mut Connection,
    req: &PushRequest,
    now_ms: i64,
) -> Result<PushOutcome, StoreError> {
    let tx = c.transaction()?;
    let (mut stored, mut kept, mut future) = (0, 0, 0);
    let mut acked_seq = 0;
    for r in &req.records {
        if apply_one(&tx, r, now_ms)? {
            stored += 1;
        } else {
            kept += 1;
        }
        if r.changed_at_ms > now_ms + FUTURE_MS {
            future += 1;
        }
        acked_seq = acked_seq.max(r.seq.unwrap_or(0));
    }
    tx.commit()?;
    Ok(PushOutcome {
        acked_seq,
        stored,
        kept,
        future,
    })
}

/// The shared path for seed and web edits: (stored, kept).
pub(super) fn apply_records(
    c: &mut Connection,
    records: &[Record],
    now_ms: i64,
) -> Result<(usize, usize), StoreError> {
    let tx = c.transaction()?;
    let out = apply_records_in(&tx, records, now_ms)?;
    tx.commit()?;
    Ok(out)
}

/// `apply_records` inside the caller's transaction, so other writes can commit with it.
fn apply_records_in(
    tx: &Transaction,
    records: &[Record],
    now_ms: i64,
) -> Result<(usize, usize), StoreError> {
    let (mut stored, mut kept) = (0, 0);
    for r in records {
        if apply_one(tx, r, now_ms)? {
            stored += 1;
        } else {
            kept += 1;
        }
    }
    Ok((stored, kept))
}

/// What became of a web write batch (W6).
#[derive(Debug, Clone, PartialEq)]
pub(super) enum WebWriteOutcome {
    /// All of it stored; the versions as stored, in batch order.
    Stored(Vec<PulledRecord>),
    /// The record at `index` changed since the page read it; nothing stored.
    Stale { index: usize },
    /// The record at `index` is stored with another kind; nothing stored.
    KindMismatch { index: usize },
    /// The record at `index` is a stored `set` whose `data` would change, or a stored `session` whose `data`
    /// would change outside `SESSION_CHANGEABLE`, or a stored `rest_change` whose `data` would change; nothing stored (P1,
    /// W41).
    LoggedRecord { index: usize },
}

/// The keys of a stored session's `data` a web write may change.
const SESSION_CHANGEABLE: [&str; 2] = ["variant", "rest"];

/// May a web write replace `stored` with `w`? Both may be hidden or shown (W41). A stored set keeps its `data`;
/// a stored session keeps every key but `SESSION_CHANGEABLE`. A new set or session (none stored) is free.
fn logged_record_kept(stored: &Record, w: &WebWrite) -> bool {
    let kept = |data: &Value| {
        let mut data = data.clone();
        if let Some(keys) = data.as_object_mut() {
            for key in SESSION_CHANGEABLE {
                keys.remove(key);
            }
        }
        data
    };
    match stored.kind.as_str() {
        "set" | "rest_change" => stored.data == w.data,
        "session" => kept(&stored.data) == kept(&w.data),
        _ => true,
    }
}

/// Does `w` ask for what is already stored? Then it is a write sent again (its reply was lost).
fn is_repeat(stored: &Record, w: &WebWrite) -> bool {
    stored.kind == w.kind && stored.hidden == w.hidden && stored.data == w.data
}

/// Starts the transaction an edit plans and writes in.
pub(super) fn begin(c: &mut Connection) -> Result<Transaction<'_>, StoreError> {
    Ok(c.transaction()?)
}

pub(super) fn commit(tx: Transaction<'_>) -> Result<(), StoreError> {
    Ok(tx.commit()?)
}

/// Applies a validated web batch inside `tx`, all or nothing (W6): on anything but `Stored` the caller drops `tx`,
/// which rolls back. A write equal to the stored version writes nothing and is answered with it. Every other write
/// must name the `change_no` it read (0 = new); it gets `writer`, exact time `max(now, stored + 1)` and no `seq`, so
/// it beats every version the server holds. The versions answered are read inside `tx`, as they will be committed.
pub(super) fn apply_web_writes(
    tx: &Transaction,
    writes: &[WebWrite],
    writer: &str,
    now_ms: i64,
) -> Result<WebWriteOutcome, StoreError> {
    let mut records = Vec::with_capacity(writes.len());
    for (index, w) in writes.iter().enumerate() {
        let stored = get(tx, &w.id)?;
        if stored.as_ref().is_some_and(|s| is_repeat(&s.record, w)) {
            continue;
        }
        let current = stored.as_ref().map_or(0, |s| s.change_no);
        if current != w.base_change_no {
            return Ok(WebWriteOutcome::Stale { index });
        }
        if let Some(s) = &stored
            && s.record.kind != w.kind
        {
            return Ok(WebWriteOutcome::KindMismatch { index });
        }
        if let Some(s) = &stored
            && !logged_record_kept(&s.record, w)
        {
            return Ok(WebWriteOutcome::LoggedRecord { index });
        }
        let after = stored
            .as_ref()
            .map_or(i64::MIN, |s| s.record.changed_at_ms.saturating_add(1));
        records.push(Record {
            id: w.id.clone(),
            kind: w.kind.clone(),
            changed_at_ms: now_ms.max(after),
            approx: false,
            writer: writer.to_string(),
            seq: None,
            hidden: w.hidden,
            data: w.data.clone(),
        });
    }
    let (_, kept) = apply_records_in(tx, &records, now_ms)?;
    if kept != 0 {
        // Only a stored time of i64::MAX can beat a web write; refuse rather than report a lost save.
        return Err(StoreError::Internal(
            "a web write lost to a stored version at the end of time".into(),
        ));
    }
    let mut out = Vec::with_capacity(writes.len());
    for w in writes {
        out.push(get(tx, &w.id)?.ok_or_else(|| {
            StoreError::Internal(format!("web write {} not found after commit", w.id))
        })?);
    }
    Ok(WebWriteOutcome::Stored(out))
}

/// Rows after `since` by change number. The page is `limit` scanned rows; excluded rows
/// still advance `next` so a pull never skips a change (R14).
pub(super) fn changes_since(
    c: &Connection,
    since: i64,
    limit: usize,
    exclude_writer: Option<&str>,
) -> Result<ChangesPage, StoreError> {
    let mut stmt = c.prepare(&format!(
        "SELECT {COLS} FROM records WHERE change_no > ?1 ORDER BY change_no LIMIT ?2"
    ))?;
    let mut rows = stmt
        .query_map(params![since, limit as i64 + 1], row_to_pulled)?
        .collect::<Result<Vec<_>, _>>()?;
    let more = rows.len() > limit;
    rows.truncate(limit);
    let next = rows.last().map_or(since, |r| r.change_no);
    if let Some(w) = exclude_writer {
        rows.retain(|r| r.record.writer != w);
    }
    Ok(ChangesPage {
        records: rows,
        next,
        more,
    })
}

pub(super) fn get(c: &Connection, id: &str) -> Result<Option<PulledRecord>, StoreError> {
    Ok(c.query_row(
        &format!("SELECT {COLS} FROM records WHERE id = ?1"),
        [id],
        row_to_pulled,
    )
    .optional()?)
}

pub(super) fn all_of_kind(c: &Connection, kind: &str) -> Result<Vec<PulledRecord>, StoreError> {
    let mut stmt = c.prepare(&format!(
        "SELECT {COLS} FROM records WHERE kind = ?1 ORDER BY change_no"
    ))?;
    let v = stmt
        .query_map([kind], row_to_pulled)?
        .collect::<Result<Vec<_>, _>>()?;
    Ok(v)
}

pub(super) fn max_change_no(c: &Connection) -> Result<i64, StoreError> {
    Ok(
        c.query_row("SELECT COALESCE(MAX(change_no), 0) FROM records", [], |r| {
            r.get(0)
        })?,
    )
}

pub(super) fn count(c: &Connection) -> Result<i64, StoreError> {
    Ok(c.query_row("SELECT COUNT(*) FROM records", [], |r| r.get(0))?)
}
