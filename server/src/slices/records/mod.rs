//! Owner of `records` and the changes channel (GLOSSARY "Slice owner"): the board's push, the web's writes, the
//! server's own edits and the seed all go through here. Each write checks its shape before the lock, then under one
//! lock and one transaction checks the credential again, applies the conflict rule, saves, and tells the changes
//! channel the new `max_change_no` before the lock is let go, so change numbers are told in order.

mod conflict;
mod model;
pub mod seams;
mod seed;
mod store;

pub use conflict::{Version, wins};
pub use model::{MAX_ADD_MS, MAX_REST_S, MAX_VARIANTS, MIN_ADD_MS, data_depth};

use crate::clock::Clock;
use crate::protocol::{
    ChangesResponse, Invalid, PulledRecord, PushRequest, PushResponse, WebWrite, WebWriteRequest,
    WebWriteResponse,
};
use crate::slices::db::{self, Credential, Locked, Reader, Store, StoreError};
use std::sync::Arc;
use tokio::sync::watch;

pub struct Records {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
    /// The newest `change_no` told, for the changes channel.
    changes: watch::Sender<i64>,
}

/// What an `edit` plan reads: the stored records inside the edit's own transaction.
pub struct RecordsView<'a> {
    r: Reader<'a>,
}

impl RecordsView<'_> {
    pub fn get(&self, id: &str) -> Result<Option<PulledRecord>, StoreError> {
        store::get(self.r.conn(), id)
    }

    pub fn all_of_kind(&self, kind: &str) -> Result<Vec<PulledRecord>, StoreError> {
        store::all_of_kind(self.r.conn(), kind)
    }
}

/// Why an `edit` plan wrote nothing; the adapter answers with its code.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Refusal {
    pub code: &'static str,
    pub detail: String,
}

#[derive(Debug)]
pub enum PushError {
    /// A shape fault, or the server's own writer (`bad_writer`).
    Invalid(Invalid),
    Store(StoreError),
}

#[derive(Debug)]
pub enum WriteError {
    Invalid(Invalid),
    /// The credential that authorised the write ended before the lock.
    Unauthorized,
    /// The record at `index` changed since it was read; nothing stored.
    Stale {
        index: usize,
    },
    /// The record at `index` is stored with another kind; nothing stored.
    KindMismatch {
        index: usize,
    },
    /// The record at `index` is a stored set or session whose logged data would change (P1, W41); nothing stored.
    LoggedRecord {
        index: usize,
    },
    /// The plan refused; nothing stored.
    Refused(Refusal),
    Store(StoreError),
}

impl From<StoreError> for PushError {
    fn from(e: StoreError) -> Self {
        PushError::Store(e)
    }
}

impl From<StoreError> for WriteError {
    fn from(e: StoreError) -> Self {
        WriteError::Store(e)
    }
}

impl Records {
    pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> Result<Records, StoreError> {
        let newest = store::max_change_no(&db.lock())?;
        Ok(Records {
            db,
            clock,
            changes: watch::Sender::new(newest),
        })
    }

    /// The board's batch (R10–R13): today's checks in their order, then under one lock the server's writer refused
    /// and the batch stored all or nothing. No credential re-check (spec G2). `server_time_ms` is the `now` read at
    /// the start. The content rules (`check_content`) are never run here (spec Q6): a refused board record would stay
    /// in the board's journal and never sync, against "never lose a logged set".
    pub fn push(&self, req: &PushRequest) -> Result<PushResponse, PushError> {
        model::validate_push(req).map_err(PushError::Invalid)?;
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        if req.writer == db::server_writer_in(&conn)? {
            return Err(PushError::Invalid(Invalid {
                status: 422,
                code: "bad_writer",
                index: None,
                detail: "writer is reserved for the server".into(),
                field: None,
            }));
        }
        let db_id = db::db_id_in(&conn)?;
        let out = store::apply_batch(&mut conn, req, now)?;
        self.tell_changes(&conn);
        let change_no = store::max_change_no(&conn)?;
        Ok(PushResponse {
            acked_seq: out.acked_seq,
            stored: out.stored,
            kept: out.kept,
            future: out.future,
            server_time_ms: now,
            db_id,
            change_no,
        })
    }

    /// The web app's batch (W6): the shape checks before the lock, then `edit` with these versions.
    pub fn write_web(
        &self,
        req: &WebWriteRequest,
        who: &dyn Credential,
    ) -> Result<WebWriteResponse, WriteError> {
        model::validate_web(&req.records).map_err(WriteError::Invalid)?;
        self.apply(who, |_| Ok(req.records.clone()), false)
    }

    /// A server-authored change: under one lock and one transaction `who` is checked again, `plan` reads what is
    /// stored and returns the versions to write, and they go through the web-write path (shape checks with the same
    /// codes and indexes, repeat, stale, `kind_mismatch`, `logged_record`, the server's writer and time). A plan
    /// runs under the lock: it must not call an entry point (that panics).
    pub fn edit<F>(&self, who: &dyn Credential, plan: F) -> Result<WebWriteResponse, WriteError>
    where
        F: FnOnce(&RecordsView<'_>) -> Result<Vec<WebWrite>, Refusal>,
    {
        self.apply(who, plan, true)
    }

    fn apply<F>(
        &self,
        who: &dyn Credential,
        plan: F,
        check_shape: bool,
    ) -> Result<WebWriteResponse, WriteError>
    where
        F: FnOnce(&RecordsView<'_>) -> Result<Vec<WebWrite>, Refusal>,
    {
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let tx = store::begin(&mut conn)?;
        // The credential first: the body or a hash may have taken a while since the extractor looked.
        if !who.is_live(&Reader::new(&tx), now)? {
            return Err(WriteError::Unauthorized);
        }
        let writes = plan(&RecordsView {
            r: Reader::new(&tx),
        })
        .map_err(WriteError::Refused)?;
        if check_shape {
            // A plan with nothing to write (a repeated call, say) is answered, not refused: nothing is stored or told.
            if writes.is_empty() {
                let db_id = db::db_id_in(&tx)?;
                return Ok(WebWriteResponse {
                    records: Vec::new(),
                    db_id,
                });
            }
            model::validate_web(&writes).map_err(WriteError::Invalid)?;
        }
        // The content rules (web and MCP writes, never a push: spec Q6), against the stored version of each record,
        // after every shape check and before the store's own checks (stale, kind, logged record).
        for (index, w) in writes.iter().enumerate() {
            let stored = store::get(&tx, &w.id)?.filter(|s| s.record.kind == w.kind);
            model::check_content(&w.kind, &w.data, stored.as_ref().map(|s| &s.record.data))
                .map_err(|f| {
                    WriteError::Invalid(Invalid {
                        status: 422,
                        code: f.code,
                        index: Some(index),
                        detail: f.detail,
                        field: Some(f.field),
                    })
                })?;
        }
        let writer = db::server_writer_in(&tx)?;
        let db_id = db::db_id_in(&tx)?;
        // Dropping `tx` on any refusal rolls back.
        let records = match store::apply_web_writes(&tx, &writes, &writer, now)? {
            store::WebWriteOutcome::Stored(records) => records,
            store::WebWriteOutcome::Stale { index } => return Err(WriteError::Stale { index }),
            store::WebWriteOutcome::KindMismatch { index } => {
                return Err(WriteError::KindMismatch { index });
            }
            store::WebWriteOutcome::LoggedRecord { index } => {
                return Err(WriteError::LoggedRecord { index });
            }
        };
        store::commit(tx)?;
        self.tell_changes(&conn);
        Ok(WebWriteResponse { records, db_id })
    }

    /// Applies `protocol/seed.json` on every start, so records added to it later reach old databases. A seed
    /// version has the seed writer and its seed revision as its time (0, then one more per change of the seed
    /// record), so a stored edit or hide always wins, a newer revision replaces an older one, and an unchanged record
    /// is a tie: nothing comes back and no change number moves. Returns how many records were stored.
    pub fn apply_seed(&self) -> Result<usize, StoreError> {
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let (stored, _) = store::apply_records(&mut conn, &seed::seed_records(), now)?;
        self.tell_changes(&conn);
        Ok(stored)
    }

    /// A pull page (R14) with the database id, under one lock.
    pub fn changes(
        &self,
        since: i64,
        limit: usize,
        exclude_writer: Option<&str>,
    ) -> Result<ChangesResponse, StoreError> {
        let conn = self.db.lock();
        let db_id = db::db_id_in(&conn)?;
        let page = store::changes_since(&conn, since, limit, exclude_writer)?;
        Ok(ChangesResponse {
            records: page.records,
            next: page.next,
            more: page.more,
            db_id,
        })
    }

    pub fn get(&self, id: &str) -> Result<Option<PulledRecord>, StoreError> {
        store::get(&self.db.lock(), id)
    }

    /// Every record of each kind (hidden ones too), under one lock, in `change_no` order.
    pub fn all_of_kinds<const N: usize>(
        &self,
        kinds: [&str; N],
    ) -> Result<[Vec<PulledRecord>; N], StoreError> {
        let conn = self.db.lock();
        let mut out: [Vec<PulledRecord>; N] = std::array::from_fn(|_| Vec::new());
        for (slot, kind) in out.iter_mut().zip(kinds) {
            *slot = store::all_of_kind(&conn, kind)?;
        }
        Ok(out)
    }

    pub fn max_change_no(&self) -> Result<i64, StoreError> {
        store::max_change_no(&self.db.lock())
    }

    pub fn count(&self) -> Result<i64, StoreError> {
        store::count(&self.db.lock())
    }

    /// The newest `change_no`; a reader that falls behind sees only the latest.
    pub fn subscribe_changes(&self) -> watch::Receiver<i64> {
        self.changes.subscribe()
    }

    /// Still under the lock, after the commit: tells the subscribers when the newest `change_no` rose.
    fn tell_changes(&self, conn: &Locked<'_>) {
        match store::max_change_no(conn) {
            Ok(newest) => {
                self.changes.send_if_modified(|told| {
                    let rose = newest > *told;
                    if rose {
                        *told = newest;
                    }
                    rose
                });
            }
            Err(e) => eprintln!("changes channel: {e}"),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;
    use crate::protocol::Record;
    use crate::slices::db::test_support::TestWho;
    use serde_json::{Value, json};

    const T0: i64 = 1_798_106_400_000;
    const W_A: &str = "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1";

    fn live() -> TestWho {
        TestWho::live()
    }

    fn records() -> Records {
        let db = Arc::new(Store::open_in_memory().unwrap());
        Records::new(db, Arc::new(FixedClock::new(T0))).unwrap()
    }

    fn id(n: u32) -> String {
        format!("{n:032x}")
    }

    fn pushed(kind: &str, n: u32, seq: i64, data: Value) -> PushRequest {
        PushRequest {
            writer: W_A.into(),
            sent_at_ms: T0,
            records: vec![Record {
                id: id(n),
                kind: kind.into(),
                changed_at_ms: T0,
                approx: false,
                writer: W_A.into(),
                seq: Some(seq),
                hidden: false,
                data,
            }],
        }
    }

    fn web(kind: &str, n: u32, base: i64, data: Value) -> WebWrite {
        WebWrite {
            id: id(n),
            kind: kind.into(),
            hidden: false,
            data,
            base_change_no: base,
        }
    }

    #[test]
    fn write_web_refuses_an_ended_credential() {
        let r = records();
        let before = r.count().unwrap();
        let ended = TestWho::ended();
        let req = WebWriteRequest {
            records: vec![web("exercise", 1, 0, json!({"name": "Row"}))],
        };
        assert!(matches!(
            r.write_web(&req, &ended),
            Err(WriteError::Unauthorized)
        ));
        assert_eq!(r.count().unwrap(), before);
        assert!(r.get(&id(1)).unwrap().is_none());
    }

    #[test]
    fn edit_plan_sees_its_own_transaction() {
        let r = records();
        r.push(&pushed("exercise", 1, 1, json!({"name": "Row"})))
            .unwrap();
        let before = r.max_change_no().unwrap();
        let out = r.edit(&live(), |view| {
            let stored = view
                .get(&id(1))
                .unwrap()
                .expect("the plan reads the stored record");
            assert_eq!(stored.record.data, json!({"name": "Row"}));
            assert_eq!(view.all_of_kind("exercise").unwrap().len(), 1);
            Err(Refusal {
                code: "no",
                detail: "the plan says no".into(),
            })
        });
        match out {
            Err(WriteError::Refused(refusal)) => assert_eq!(refusal.code, "no"),
            other => panic!("expected a refusal, got {other:?}"),
        }
        assert_eq!(r.max_change_no().unwrap(), before);
    }

    fn rest_change_data(add_ms: i64) -> Value {
        json!({"session_id": id(5), "set_id": id(6), "add_ms": add_ms})
    }

    fn hide(n: u32, kind: &str, base: i64, data: Value) -> WebWrite {
        WebWrite {
            hidden: true,
            ..web(kind, n, base, data)
        }
    }

    #[test]
    fn a_stored_rest_change_keeps_its_data() {
        let r = records();
        let stored = r
            .edit(&live(), |_| {
                Ok(vec![web("rest_change", 1, 0, rest_change_data(60000))])
            })
            .unwrap();
        let base = stored.records[0].change_no;
        let out = r.edit(&live(), |_| {
            Ok(vec![web("rest_change", 1, base, rest_change_data(120000))])
        });
        assert!(matches!(out, Err(WriteError::LoggedRecord { index: 0 })));
        let hidden = r
            .edit(&live(), |_| {
                Ok(vec![hide(1, "rest_change", base, rest_change_data(60000))])
            })
            .unwrap();
        assert!(hidden.records[0].record.hidden);
    }

    #[test]
    fn a_pushed_rest_change_is_never_checked_and_stays_hideable() {
        let r = records();
        r.push(&pushed("rest_change", 2, 1, rest_change_data(5)))
            .unwrap();
        let stored = r.get(&id(2)).unwrap().unwrap();
        assert_eq!(stored.record.data["add_ms"], 5);
        let hidden = r
            .edit(&live(), |_| {
                Ok(vec![hide(
                    2,
                    "rest_change",
                    stored.change_no,
                    rest_change_data(5),
                )])
            })
            .unwrap();
        assert!(hidden.records[0].record.hidden);
    }

    #[test]
    fn edit_runs_the_web_write_rules() {
        let r = records();
        r.push(&pushed("set", 1, 1, json!({"weight_g": 1000, "reps": 5})))
            .unwrap();
        let base = r.get(&id(1)).unwrap().unwrap().change_no;
        let out = r.edit(&live(), |_| {
            Ok(vec![web(
                "set",
                1,
                base,
                json!({"weight_g": 2000, "reps": 5}),
            )])
        });
        assert!(matches!(out, Err(WriteError::LoggedRecord { index: 0 })));
        assert_eq!(
            r.get(&id(1)).unwrap().unwrap().record.data,
            json!({"weight_g": 1000, "reps": 5})
        );
        // The shape checks too, with their codes and indexes.
        let out = r.edit(&live(), |_| {
            Ok(vec![
                web("exercise", 2, 0, json!({})),
                web("exercise", 3, 0, json!(5)),
            ])
        });
        match out {
            Err(WriteError::Invalid(inv)) => {
                assert_eq!((inv.code, inv.index), ("bad_data", Some(1)))
            }
            other => panic!("expected bad_data, got {other:?}"),
        }
    }

    #[test]
    fn edit_gives_records_with_their_change_no() {
        let r = records();
        r.push(&pushed("exercise", 1, 1, json!({"name": "Row"})))
            .unwrap();
        let stored = r.get(&id(1)).unwrap().unwrap();
        let out = r
            .edit(&live(), |view| {
                let seen = view.get(&id(1)).unwrap().unwrap();
                assert_eq!(seen.change_no, stored.change_no);
                Ok(vec![web(
                    "exercise",
                    1,
                    seen.change_no,
                    json!({"name": "Rows"}),
                )])
            })
            .unwrap();
        assert_eq!(out.records.len(), 1);
        assert_eq!(out.records[0].change_no, stored.change_no + 1);
        assert_eq!(out.records[0], r.get(&id(1)).unwrap().unwrap());
    }

    #[test]
    fn edit_with_an_empty_plan_stores_and_tells_nothing() {
        let r = records();
        r.push(&pushed("exercise", 1, 1, json!({"name": "Row"})))
            .unwrap();
        let mut rx = r.subscribe_changes();
        rx.borrow_and_update();
        let (before, count) = (r.max_change_no().unwrap(), r.count().unwrap());
        let out = r.edit(&live(), |_| Ok(Vec::new())).unwrap();
        assert!(out.records.is_empty());
        assert_eq!(out.db_id, r.changes(0, 1, None).unwrap().db_id);
        assert_eq!(
            (r.max_change_no().unwrap(), r.count().unwrap()),
            (before, count)
        );
        assert!(!rx.has_changed().unwrap());
        // The web's own batch still may not be empty.
        let empty = WebWriteRequest {
            records: Vec::new(),
        };
        match r.write_web(&empty, &live()) {
            Err(WriteError::Invalid(inv)) => assert_eq!(inv.code, "empty_batch"),
            other => panic!("expected empty_batch, got {other:?}"),
        }
        // And an ended credential is refused before the plan runs.
        assert!(matches!(
            r.edit(&TestWho::ended(), |_| Ok(Vec::new())),
            Err(WriteError::Unauthorized)
        ));
    }

    #[test]
    fn changes_told_after_commit_only() {
        let r = records();
        let mut rx = r.subscribe_changes();
        rx.borrow_and_update();
        let req = pushed("set", 1, 1, json!({"weight_g": 1, "reps": 1}));
        r.push(&req).unwrap();
        assert!(rx.has_changed().unwrap());
        assert_eq!(*rx.borrow_and_update(), r.max_change_no().unwrap());
        // The same push again stores nothing and tells nothing.
        let again = r.push(&req).unwrap();
        assert_eq!(again.stored, 0);
        assert!(!rx.has_changed().unwrap());
        // A seed on a seeded store changes nothing.
        assert!(r.apply_seed().unwrap() > 0);
        assert!(rx.has_changed().unwrap());
        rx.borrow_and_update();
        assert_eq!(r.apply_seed().unwrap(), 0);
        assert!(!rx.has_changed().unwrap());
        // A refused write tells nothing.
        let _ = r.edit(&live(), |_| {
            Err(Refusal {
                code: "no",
                detail: String::new(),
            })
        });
        assert!(!rx.has_changed().unwrap());
    }
}
