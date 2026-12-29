//! The open changes channel streams, by the device or web session that opened each: the cap, and the signal that
//! closes a stream when that device is revoked or that session ends.
//!
//! Lock order: store, then hub. `open` takes a place under the store lock that checked its credential, so an end
//! committed later always finds it here.

use crate::clock::Clock;
use crate::slices::db::{Credential, Reader, Store, StoreError};
use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard};
use tokio::sync::oneshot;

/// The most streams open at once.
pub const MAX_STREAMS: usize = 64;

#[derive(PartialEq, Eq)]
pub enum Owner {
    Device(i64),
    Session(String),
}

pub struct Streams {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
    hub: Mutex<Open>,
}

#[derive(Debug)]
pub enum OpenError {
    /// The device or web session that authorised the stream ended since.
    Unauthorized,
    /// `MAX_STREAMS` are open.
    Busy,
    Store(StoreError),
}

#[derive(Default)]
struct Open {
    next: u64,
    open: HashMap<u64, (Owner, oneshot::Sender<()>)>,
}

/// One stream's place in the hub, given back when dropped.
pub struct Place {
    hub: Arc<Streams>,
    id: u64,
    /// Resolves when the stream's device or session has ended.
    pub ended: oneshot::Receiver<()>,
}

impl Drop for Place {
    fn drop(&mut self) {
        self.hub.lock().open.remove(&self.id);
    }
}

impl Streams {
    pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> Streams {
        Streams {
            db,
            clock,
            hub: Mutex::default(),
        }
    }

    fn lock(&self) -> MutexGuard<'_, Open> {
        self.hub.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// A place for `owner`'s stream, while `who` (the credential that authorised it) is still live: checked under the
    /// store lock, and the place taken under it too, so a revocation or a session end since the extractor ran either
    /// refuses here or finds the stream in the hub.
    pub fn open(self: &Arc<Self>, owner: Owner, who: &dyn Credential) -> Result<Place, OpenError> {
        let now = self.clock.now_ms();
        let conn = self.db.lock();
        if !who
            .is_live(&Reader::new(&conn), now)
            .map_err(OpenError::Store)?
        {
            return Err(OpenError::Unauthorized);
        }
        let mut streams = self.lock();
        if streams.open.len() >= MAX_STREAMS {
            return Err(OpenError::Busy);
        }
        let (end, ended) = oneshot::channel();
        streams.next += 1;
        let id = streams.next;
        streams.open.insert(id, (owner, end));
        Ok(Place {
            hub: self.clone(),
            id,
            ended,
        })
    }

    fn close(&self, owner: Owner) {
        // A dropped sender resolves the stream's `ended`.
        self.lock().open.retain(|_, (o, _)| *o != owner);
    }

    pub fn close_device(&self, device_id: i64) {
        self.close(Owner::Device(device_id));
    }

    pub fn close_session(&self, session_hash: &str) {
        self.close(Owner::Session(session_hash.to_string()));
    }

    pub fn open_streams(&self) -> usize {
        self.lock().open.len()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;
    use crate::slices::db::test_support::TestWho;

    fn streams() -> Arc<Streams> {
        let db = Arc::new(Store::open_in_memory().unwrap());
        Arc::new(Streams::new(db, Arc::new(FixedClock::new(0))))
    }

    #[test]
    fn open_refuses_an_ended_credential() {
        let s = streams();
        let who = TestWho::live();
        let place = s.open(Owner::Device(1), &who).unwrap();
        who.end();
        assert!(matches!(
            s.open(Owner::Device(1), &who),
            Err(OpenError::Unauthorized)
        ));
        assert_eq!(s.open_streams(), 1);
        drop(place);
        assert_eq!(s.open_streams(), 0);
    }

    #[test]
    fn open_refuses_past_the_cap() {
        let s = streams();
        let who = TestWho::live();
        let places: Vec<_> = (0..MAX_STREAMS)
            .map(|i| s.open(Owner::Device(i as i64), &who).unwrap())
            .collect();
        assert!(matches!(
            s.open(Owner::Device(99), &who),
            Err(OpenError::Busy)
        ));
        drop(places);
        assert!(s.open(Owner::Device(99), &who).is_ok());
    }
}
