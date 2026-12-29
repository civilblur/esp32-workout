//! Home Assistant live state on the changes channel (plan 6e): the frames a web stream gets, never a device's.
//!
//! - `{"type":"ha_status","status"}` on every status change; `{"type":"ha_state","entity_id","state","attributes"}`
//!   on every real change of a watched entity (the media player, and the volume control when it is another; their six
//!   trimmed attributes).
//! - On open, and after the stream's reader lagged behind the 64-slot broadcast, the current status, then each watched
//!   entity's current state that is known (`HaHandle::snapshot`), so a page never waits for the next change (ruling
//!   R23).
//! - Size: a device's frames stay within the channel's 256 bytes (it never gets these). `ha_status` is far below
//!   that; `ha_state` is at most `MAX_STATE_FRAME_BYTES` (1 KiB, the channel's other cap): string values are cut to
//!   `MAX_TEXT_BYTES` on a character boundary, and shorter still in the rare case that is not enough.

use crate::slices::home_assistant::client::{HaEvent, HaStatus};
use serde_json::{Map, Value, json};
use tokio::sync::broadcast::{self, error::RecvError};

/// The most an `ha_state` frame takes.
pub const MAX_STATE_FRAME_BYTES: usize = 1024;
/// The most bytes of one string value (a song title, an artist) in an `ha_state` frame.
pub const MAX_TEXT_BYTES: usize = 256;

pub fn status_frame(status: HaStatus) -> String {
    json!({"type": "ha_status", "status": status.as_str()}).to_string()
}

/// The `ha_state` frame of a `HaEvent::State` (`None` for a status), within `MAX_STATE_FRAME_BYTES`.
pub fn state_frame(event: &HaEvent) -> Option<String> {
    let HaEvent::State {
        entity_id,
        state,
        attributes,
    } = event
    else {
        return None;
    };
    // Escapes can make a cut string longer on the wire, so the cut tightens until the frame fits; at 0 the frame
    // is the entity id (at most 255 bytes, no escapes) and numbers, which always fit.
    let mut limit = MAX_TEXT_BYTES;
    loop {
        let frame = json!({"type": "ha_state", "entity_id": entity_id, "state": cut(state, limit),
            "attributes": cut_values(attributes, limit)})
        .to_string();
        if frame.len() <= MAX_STATE_FRAME_BYTES || limit == 0 {
            return Some(frame);
        }
        limit /= 2;
    }
}

/// The frames that catch a reader up: the status, then each state that is known.
pub fn snapshot_frames(snapshot: (HaStatus, Vec<HaEvent>)) -> Vec<String> {
    let (status, current) = snapshot;
    let mut frames = vec![status_frame(status)];
    frames.extend(current.iter().filter_map(state_frame));
    frames
}

/// What a web stream sends for one receive from the broadcast: the event's frame, or after `Lagged` the snapshot
/// (`snapshot` is read only then). `None` when the broadcast has closed.
pub fn frames_for(
    received: Result<HaEvent, RecvError>,
    snapshot: impl FnOnce() -> (HaStatus, Vec<HaEvent>),
) -> Option<Vec<String>> {
    match received {
        Ok(HaEvent::Status(status)) => Some(vec![status_frame(status)]),
        Ok(event) => Some(state_frame(&event).into_iter().collect()),
        Err(RecvError::Lagged(_)) => Some(snapshot_frames(snapshot())),
        Err(RecvError::Closed) => None,
    }
}

/// `frames_for` for a stream's own receiver: after `Lagged` the receiver starts over from now (else it would go on
/// with the stale events it still holds), and only then is the snapshot read, so nothing after it is missed.
pub fn catch_up(
    rx: &mut broadcast::Receiver<HaEvent>,
    received: Result<HaEvent, RecvError>,
    snapshot: impl FnOnce() -> (HaStatus, Vec<HaEvent>),
) -> Option<Vec<String>> {
    if let Err(RecvError::Lagged(_)) = received {
        *rx = rx.resubscribe();
    }
    frames_for(received, snapshot)
}

/// `s`, cut to at most `max` bytes on a character boundary.
fn cut(s: &str, max: usize) -> &str {
    if s.len() <= max {
        return s;
    }
    let mut end = max;
    while !s.is_char_boundary(end) {
        end -= 1;
    }
    &s[..end]
}

/// The attributes with every string cut to `max` bytes; a list or an object (none of the six is one) becomes null.
fn cut_values(attributes: &Value, max: usize) -> Value {
    let Some(map) = attributes.as_object() else {
        return Value::Object(Map::new());
    };
    let cut_map = map
        .iter()
        .map(|(k, v)| {
            let v = match v {
                Value::String(s) => Value::String(cut(s, max).to_string()),
                Value::Array(_) | Value::Object(_) => Value::Null,
                other => other.clone(),
            };
            (k.clone(), v)
        })
        .collect();
    Value::Object(cut_map)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn state(title: &str, state: &str) -> HaEvent {
        HaEvent::State {
            entity_id: "media_player.lr".into(),
            state: state.into(),
            attributes: json!({"media_title": title, "media_artist": "Band", "media_duration": 200,
                "volume_level": 0.4}),
        }
    }

    #[test]
    fn frames_are_the_protocols() {
        let frame: Value = serde_json::from_str(&status_frame(HaStatus::Unreachable)).unwrap();
        assert_eq!(frame, json!({"type": "ha_status", "status": "unreachable"}));
        let frame: Value =
            serde_json::from_str(&state_frame(&state("Song", "playing")).unwrap()).unwrap();
        assert_eq!(
            frame,
            json!({"type": "ha_state", "entity_id": "media_player.lr", "state": "playing",
                "attributes": {"media_title": "Song", "media_artist": "Band", "media_duration": 200,
                    "volume_level": 0.4}})
        );
        assert_eq!(state_frame(&HaEvent::Status(HaStatus::Connected)), None);
    }

    #[test]
    fn a_long_title_is_cut_on_a_character_boundary() {
        let title = "é".repeat(400);
        let frame = state_frame(&state(&title, "playing")).unwrap();
        assert!(frame.len() <= MAX_STATE_FRAME_BYTES, "{}", frame.len());
        let v: Value = serde_json::from_str(&frame).unwrap();
        let got = v["attributes"]["media_title"].as_str().unwrap();
        assert_eq!(got, "é".repeat(MAX_TEXT_BYTES / 2));
        assert_eq!(v["attributes"]["media_artist"], "Band");
    }

    #[test]
    fn escapes_that_overflow_tighten_the_cut() {
        // A control character takes 6 bytes escaped: 256 of them would be 1536.
        let title = "\u{1}".repeat(1000);
        let state_text = "\u{2}".repeat(300);
        let frame = state_frame(&state(&title, &state_text)).unwrap();
        assert!(frame.len() <= MAX_STATE_FRAME_BYTES, "{}", frame.len());
        let v: Value = serde_json::from_str(&frame).unwrap();
        assert_eq!(v["entity_id"], "media_player.lr");
        assert_eq!(v["attributes"]["media_duration"], 200);
    }

    /// Task review M1: a reader that lagged starts over from now, so after the snapshot it gets only newer events,
    /// never the stale ones the 64-slot broadcast still held.
    #[test]
    fn a_lagged_reader_gets_the_snapshot_then_only_newer_events() {
        use tokio::sync::broadcast::{self, error::TryRecvError};
        let (tx, mut rx) =
            broadcast::channel(crate::slices::home_assistant::client::EVENTS_CAPACITY);
        let at = |n: i64| HaEvent::State {
            entity_id: "media_player.lr".into(),
            state: "playing".into(),
            attributes: json!({"media_position": n}),
        };
        for n in 1..=70 {
            tx.send(at(n)).unwrap();
        }
        let received = match rx.try_recv() {
            Err(TryRecvError::Lagged(n)) => Err(RecvError::Lagged(n)),
            other => panic!("expected a lag, got {other:?}"),
        };
        let frames = catch_up(&mut rx, received, || (HaStatus::Connected, vec![at(70)])).unwrap();
        assert_eq!(
            frames,
            vec![
                status_frame(HaStatus::Connected),
                state_frame(&at(70)).unwrap()
            ]
        );
        assert!(matches!(rx.try_recv(), Err(TryRecvError::Empty)));
        tx.send(at(71)).unwrap();
        assert_eq!(rx.try_recv().unwrap(), at(71));
    }

    #[test]
    fn lagged_sends_the_snapshot() {
        let current = state("Song", "playing");
        // The media player and its volume control: both again.
        let volume = HaEvent::State {
            entity_id: "media_player.amp".into(),
            state: "on".into(),
            attributes: json!({"volume_level": 0.3}),
        };
        let frames = frames_for(Err(RecvError::Lagged(3)), || {
            (HaStatus::Connected, vec![current.clone(), volume.clone()])
        })
        .unwrap();
        assert_eq!(
            frames,
            vec![
                status_frame(HaStatus::Connected),
                state_frame(&current).unwrap(),
                state_frame(&volume).unwrap()
            ]
        );
        let frames = frames_for(Err(RecvError::Lagged(1)), || {
            (HaStatus::Unreachable, Vec::new())
        })
        .unwrap();
        assert_eq!(frames, vec![status_frame(HaStatus::Unreachable)]);
        // The snapshot is read only when lagging.
        let frames =
            frames_for(Ok(HaEvent::Status(HaStatus::Connecting)), || unreachable!()).unwrap();
        assert_eq!(frames, vec![status_frame(HaStatus::Connecting)]);
        assert_eq!(frames_for(Err(RecvError::Closed), || unreachable!()), None);
    }
}
