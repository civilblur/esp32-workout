//! Owner of `pictures`: the exercise pictures the web app uploads, kept in the database so the backups carry them.
//! None is ever deleted.

pub mod seams;
mod store;

use crate::clock::Clock;
use crate::protocol::MAX_PICTURES_BYTES;
use crate::slices::db::{Credential, Reader, Store, StoreError};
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
        let conn = self.db.lock();
        if !who.is_live(&Reader::new(&conn), now)? {
            return Err(PictureError::Unauthorized);
        }
        let is_new = store::get(&conn, &store::id_of(bytes))?.is_none();
        if is_new && store::total_bytes(&conn)? + bytes.len() as i64 > MAX_PICTURES_BYTES {
            return Err(PictureError::Full);
        }
        Ok(store::put(&conn, bytes, now)?)
    }

    pub fn read(&self, id: &str) -> Result<Option<Vec<u8>>, StoreError> {
        store::get(&self.db.lock(), id)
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
}
