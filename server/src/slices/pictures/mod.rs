//! Owner of `pictures`: the exercise pictures the web app uploads, kept in the database so the backups carry them.
//! None is ever deleted.

mod model;
pub mod seams;
mod store;

use crate::clock::Clock;
use crate::protocol::MAX_PICTURES_BYTES;
use crate::slices::db::{Change, Credential, LoggedChange, Owner, Reader, Store, StoreError};
use serde_json::json;
use std::sync::Arc;

#[derive(Debug)]
pub enum PictureError {
    /// Not a JPEG's first and last marker.
    BadPicture,
    /// No room under `MAX_PICTURES_BYTES`.
    Full,
    Unauthorized,
    Store(StoreError),
}

impl From<StoreError> for PictureError {
    fn from(e: StoreError) -> Self {
        PictureError::Store(e)
    }
}

pub struct Pictures {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
}

impl Pictures {
    pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> Pictures {
        Pictures { db, clock }
    }

    /// Stores a JPEG unless it is stored already: `(id, is_new)`. The markers first; then under one lock `who`
    /// checked again (the body was read after auth), the size limit and the insert (R29).
    pub fn upload(
        &self,
        bytes: &[u8],
        who: &dyn Credential,
    ) -> Result<(String, bool), PictureError> {
        // The first and last marker of a JPEG; the picture is not decoded.
        if !(bytes.starts_with(&[0xFF, 0xD8, 0xFF]) && bytes.ends_with(&[0xFF, 0xD9])) {
            return Err(PictureError::BadPicture);
        }
        let now = self.clock.now_ms();
        self.db.lock().write(now, |tx| {
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(PictureError::Unauthorized);
            }
            let is_new = store::get(tx, &store::id_of(bytes))?.is_none();
            if is_new && store::total_bytes(tx)? + bytes.len() as i64 > MAX_PICTURES_BYTES {
                return Err(PictureError::Full);
            }
            let (id, added) = store::put(tx, bytes, now)?;
            let changes = if added {
                vec![added_change(&id, bytes, now, who.id_scope())]
            } else {
                Vec::new()
            };
            Ok(((id, added), changes))
        })
    }

    /// Replays a `pictures` `added` entry (a restore): the bytes, under their own id only, with no size limit (a
    /// picture once taken is kept).
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> {
        let bad = |what: &str| StoreError::Internal(format!("change log entry {}: {what}", e.n));
        if e.kind != "added" {
            return Err(bad(&format!("unknown kind {}", e.kind)));
        }
        let bytes = e.body["bytes"]
            .as_str()
            .and_then(model::base64_decode)
            .ok_or_else(|| bad("bytes are not base64"))?;
        if e.body["id"].as_str() != Some(store::id_of(&bytes).as_str()) {
            return Err(bad("the bytes are not the picture's id"));
        }
        let at = e.body["created_at_ms"].as_i64().unwrap_or(e.at_ms);
        self.db
            .lock()
            .replay(e.n, |tx| store::put(tx, &bytes, at).map(|_| ()))
    }

    pub fn read(&self, id: &str) -> Result<Option<Vec<u8>>, StoreError> {
        store::get(&self.db.lock(), id)
    }
}

fn added_change(id: &str, bytes: &[u8], now_ms: i64, by: String) -> Change {
    Change {
        owner: Owner::Pictures,
        kind: "added",
        by,
        body: json!({"id": id, "bytes": model::base64_encode(bytes), "created_at_ms": now_ms}),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;
    use crate::slices::db::test_support::TestWho;

    const JPEG: &[u8] = &[0xFF, 0xD8, 0xFF, 0xE0, 0xFF, 0xD9];

    #[test]
    fn upload_refuses_an_ended_credential() {
        let db = Arc::new(Store::open_in_memory().unwrap());
        let p = Pictures::new(db, Arc::new(FixedClock::new(0)));
        let who = TestWho::live();
        let (id, is_new) = p.upload(JPEG, &who).unwrap();
        assert!(is_new);
        who.end();
        let other = [0xFF, 0xD8, 0xFF, 0x01, 0xFF, 0xD9];
        assert!(matches!(
            p.upload(&other, &who),
            Err(PictureError::Unauthorized)
        ));
        assert_eq!(seams::total_bytes(&p).unwrap(), JPEG.len() as i64);
        assert_eq!(p.read(&id).unwrap().as_deref(), Some(JPEG));
        // The markers are checked before anything else.
        assert!(matches!(
            p.upload(b"no", &who),
            Err(PictureError::BadPicture)
        ));
    }

    fn logged_pictures(name: &str) -> Pictures {
        Pictures::new(
            crate::slices::db::test_support::logged_store(name),
            Arc::new(FixedClock::new(T0)),
        )
    }

    const T0: i64 = 1_798_106_400_000;

    fn jpeg(fill: u8, len: usize) -> Vec<u8> {
        let mut b = vec![0xFF, 0xD8, 0xFF];
        b.resize(len.max(5) - 2, fill);
        b.extend_from_slice(&[0xFF, 0xD9]);
        b
    }

    #[test]
    fn a_new_picture_logs_its_bytes() {
        use crate::slices::db::{Owner, test_support::last_of};
        let p = logged_pictures("new");
        let (id, _) = p.upload(JPEG, &TestWho::live()).unwrap();
        let e = last_of(&p.db, Owner::Pictures, "added");
        assert_eq!(e.body["id"], id);
        assert_eq!(e.by, "test:1");
        let b64 = e.body["bytes"].as_str().unwrap();
        assert_eq!(model::base64_decode(b64).unwrap(), JPEG);
    }

    #[test]
    fn the_same_picture_again_logs_nothing() {
        let p = logged_pictures("again");
        p.upload(JPEG, &TestWho::live()).unwrap();
        let before = crate::slices::db::test_support::logged(&p.db).len();
        let (_, is_new) = p.upload(JPEG, &TestWho::live()).unwrap();
        assert!(!is_new);
        assert_eq!(crate::slices::db::test_support::logged(&p.db).len(), before);
    }

    fn added(n: i64, bytes: &[u8]) -> crate::slices::db::LoggedChange {
        crate::slices::db::LoggedChange {
            n,
            at_ms: T0,
            by: "test:1".into(),
            owner: crate::slices::db::Owner::Pictures,
            kind: "added".into(),
            body: serde_json::json!({
                "id": store::id_of(bytes),
                "bytes": model::base64_encode(bytes),
                "created_at_ms": T0,
            }),
        }
    }

    #[test]
    fn replay_restores_the_bytes_over_the_limit() {
        let p = Pictures::new(
            Arc::new(Store::enforcing_for_tests().unwrap()),
            Arc::new(FixedClock::new(T0)),
        );
        // The store full: one blob of the whole limit (not base64'd through a replay, which is slow in a debug build).
        p.db.lock()
            .write(T0, |tx| {
                store::put_zeros_for_tests(tx, "full", MAX_PICTURES_BYTES)?;
                let change = added_change("full", b"", T0, "test".into());
                Ok::<_, StoreError>(((), vec![change]))
            })
            .unwrap();
        assert_eq!(seams::total_bytes(&p).unwrap(), MAX_PICTURES_BYTES);
        let more = jpeg(2, 10);
        p.replay(&added(3, &more)).unwrap();
        assert_eq!(
            p.read(&store::id_of(&more)).unwrap().as_deref(),
            Some(&more[..])
        );
        // Replayed twice: still one copy.
        p.replay(&added(4, &more)).unwrap();
        assert_eq!(
            seams::total_bytes(&p).unwrap(),
            MAX_PICTURES_BYTES + more.len() as i64
        );
    }

    #[test]
    fn replay_refuses_bytes_that_are_not_the_id() {
        let p = Pictures::new(
            Arc::new(Store::enforcing_for_tests().unwrap()),
            Arc::new(FixedClock::new(T0)),
        );
        let mut e = added(2, JPEG);
        e.body["id"] = serde_json::json!(store::id_of(b"other"));
        assert!(p.replay(&e).is_err());
        assert_eq!(seams::total_bytes(&p).unwrap(), 0);
    }
}
