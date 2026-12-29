//! The open changes channel streams, by the device or web session that opened each: the cap, and the signal that
//! closes a stream when that device is revoked or that session ends.
//!
//! Lock order: store, then hub. A caller opens a stream under the store lock that checked its credential, so an end
//! committed later always finds it here.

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

#[derive(Default)]
pub struct StreamHub {
    streams: Mutex<Streams>,
}

#[derive(Default)]
struct Streams {
    next: u64,
    open: HashMap<u64, (Owner, oneshot::Sender<()>)>,
}

/// One stream's place in the hub, given back when dropped.
pub struct Place {
    hub: Arc<StreamHub>,
    id: u64,
    /// Resolves when the stream's device or session has ended.
    pub ended: oneshot::Receiver<()>,
}

impl Drop for Place {
    fn drop(&mut self) {
        self.hub.lock().open.remove(&self.id);
    }
}

impl StreamHub {
    fn lock(&self) -> MutexGuard<'_, Streams> {
        self.streams.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// `None` when `MAX_STREAMS` are open.
    pub fn open(self: &Arc<Self>, owner: Owner) -> Option<Place> {
        let mut streams = self.lock();
        if streams.open.len() >= MAX_STREAMS {
            return None;
        }
        let (end, ended) = oneshot::channel();
        streams.next += 1;
        let id = streams.next;
        streams.open.insert(id, (owner, end));
        Some(Place {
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
