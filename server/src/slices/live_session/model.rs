//! The live session state (GLOSSARY "Live session state"; spec `2026-12-30-shared-live-state-design.md`), as the
//! `live` message carries it.

use serde::Serialize;
use std::sync::Arc;

/// At most this many twins are named: the most recently started (review M5: the message stays under 1 KiB).
pub const MAX_TWINS: usize = 8;
/// A set stamped further ahead of now than this is not a candidate yet (L1).
pub const FUTURE_SLACK_MS: i64 = 60_000;
/// The `live` message's size limit.
pub const MAX_MESSAGE_BYTES: usize = 1024;

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct LastSet {
    pub id: String,
    pub exercise_id: String,
    pub logged_at_ms: i64,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct RestView {
    pub set_id: String,
    pub ends_at_ms: i64,
    pub total_ms: i64,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct NextView {
    pub exercise_id: String,
    pub set_no: i64,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct LiveSessionView {
    pub id: String,
    pub twins: Vec<String>,
    pub routine_id: Option<String>,
    pub variant: Option<i64>,
    pub started_at_ms: i64,
    pub ends_at_ms: i64,
    pub last_set: LastSet,
    pub rest: Option<RestView>,
    pub next: Option<NextView>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LiveState {
    pub db_id: String,
    /// The newest change number of the records it was decided from.
    pub change_no: i64,
    pub session: Option<LiveSessionView>,
}

/// A decided state, serialised once for every stream.
#[derive(Debug)]
pub struct Published {
    pub state: LiveState,
    session_json: Arc<str>,
}

impl Published {
    /// Serialises once. A state whose message would pass `MAX_MESSAGE_BYTES` drops its oldest twins first; one still
    /// over without twins (no rule should let that through) is published with no session, and logged.
    pub fn new(mut state: LiveState) -> Published {
        loop {
            let published = Published::serialised(state);
            if published.message(i64::MIN).len() <= MAX_MESSAGE_BYTES {
                return published;
            }
            state = published.state;
            match state.session.as_mut() {
                Some(s) if !s.twins.is_empty() => {
                    s.twins.remove(0);
                }
                Some(_) => {
                    eprintln!(
                        "live session: the state is over {MAX_MESSAGE_BYTES} bytes; sent without a session"
                    );
                    state.session = None;
                }
                None => {
                    // The database id alone is too long: never from this server.
                    state.db_id.clear();
                }
            }
        }
    }

    fn serialised(state: LiveState) -> Published {
        let session_json = serde_json::to_string(&state.session).unwrap_or_else(|_| "null".into());
        Published {
            state,
            session_json: session_json.into(),
        }
    }

    /// The `live` message at `server_time_ms`.
    pub fn message(&self, server_time_ms: i64) -> String {
        format!(
            r#"{{"type":"live","db_id":{},"change_no":{},"server_time_ms":{server_time_ms},"session":{}}}"#,
            serde_json::Value::String(self.state.db_id.clone()),
            self.state.change_no,
            self.session_json
        )
    }
}
