//! The live session state's one decider (GLOSSARY "Live session state"; spec `2026-12-30-shared-live-state-design.md`,
//! "The server: the `live_session` slice"). A projection, not an owner: no table, no writes; it reads only through
//! `records.changes`. Each page of that read is one locked read giving the records, `next` and `db_id` together, and
//! nothing is decided until a page says no `more`, so a published state is stamped with exactly the newest change
//! number of the records it was decided from. Published on every new change number (a device waiting for its write's
//! number is never left waiting), at the running session's end (L7) and when a set stamped ahead becomes a candidate;
//! nothing before the first full load.

mod index;
mod model;
#[cfg(test)]
mod tests;

pub use index::LiveIndex;
pub use model::{
    LastSet, LiveSessionView, LiveState, MAX_MESSAGE_BYTES, MAX_TWINS, NextView, Published,
    RestView,
};

use crate::clock::Clock;
use crate::slices::db::StoreError;
use crate::slices::records::Records;
use std::sync::{Arc, Mutex, Once};
use std::time::Duration;
use tokio::sync::watch;

/// One page of the read.
const PAGE: usize = 500;

pub struct LiveSession {
    records: Arc<Records>,
    clock: Arc<dyn Clock>,
    tx: watch::Sender<Option<Arc<Published>>>,
    state: Mutex<Projection>,
    started: Once,
}

#[derive(Default)]
struct Projection {
    index: LiveIndex,
    db_id: Option<String>,
    cursor: i64,
}

impl LiveSession {
    pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Arc<LiveSession> {
        Arc::new(LiveSession {
            records,
            clock,
            tx: watch::Sender::new(None),
            state: Mutex::new(Projection::default()),
            started: Once::new(),
        })
    }

    /// Starts the task (once; needs a tokio runtime). `subscribe` starts it too.
    pub fn start(self: &Arc<Self>) {
        self.started.call_once(|| {
            let me = self.clone();
            tokio::spawn(async move { me.run().await });
        });
    }

    /// The latest published state; `None` until the first full load has ended.
    pub fn subscribe(self: &Arc<Self>) -> watch::Receiver<Option<Arc<Published>>> {
        self.start();
        self.tx.subscribe()
    }

    async fn run(self: Arc<Self>) {
        let mut changes = self.records.subscribe_changes();
        loop {
            changes.mark_unchanged();
            // Blocking SQLite reads: off the async workers.
            let me = self.clone();
            let read = tokio::task::spawn_blocking(move || me.refresh())
                .await
                .unwrap_or_else(|e| std::panic::resume_unwind(e.into_panic()));
            let wake = match read {
                Ok(wake) => wake,
                Err(e) => {
                    eprintln!("live session: read failed: {e:?}");
                    Some(self.clock.now_ms() + 1000)
                }
            };
            let sleep = wake.map(|at| {
                Duration::from_millis(u64::try_from(at - self.clock.now_ms()).unwrap_or(0))
            });
            tokio::select! {
                changed = changes.changed() => if changed.is_err() { return },
                _ = tokio::time::sleep(sleep.unwrap_or(Duration::MAX)), if sleep.is_some() => {}
            }
        }
    }

    /// Reads every new change, decides and publishes when the stamp or the state moved. Returns when to decide again
    /// without a write: the running session's end, or a set stamped ahead becoming a candidate.
    pub fn refresh(&self) -> Result<Option<i64>, StoreError> {
        let mut p = self.state.lock().unwrap_or_else(|e| e.into_inner());
        loop {
            let page = self.records.changes(p.cursor, PAGE, None)?;
            if p.db_id.as_ref() != Some(&page.db_id) {
                // A restore or the data-safety replay: another database, read again from 0.
                let fresh = p.db_id.is_some() && p.cursor > 0;
                *p = Projection {
                    db_id: Some(page.db_id.clone()),
                    ..Projection::default()
                };
                if fresh {
                    continue;
                }
            }
            p.index.apply(&page.records);
            p.cursor = page.next;
            if !page.more {
                break;
            }
        }
        let now = self.clock.now_ms();
        let state = LiveState {
            db_id: p.db_id.clone().unwrap_or_default(),
            change_no: p.cursor,
            session: p.index.decide(now),
        };
        let wake = [
            state.session.as_ref().map(|s| s.ends_at_ms),
            p.index.next_candidate_at(now),
        ]
        .into_iter()
        .flatten()
        .min();
        drop(p);
        self.tx.send_if_modified(|held| {
            if held.as_ref().is_some_and(|h| h.state == state) {
                return false;
            }
            *held = Some(Arc::new(Published::new(state)));
            true
        });
        Ok(wake)
    }
}
