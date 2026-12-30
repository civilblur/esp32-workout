//! The web app's Home Assistant actions (plan 6e, `POST /api/v1/ha/actions`): the allowlist (spec 6e "Allowlist").
//! A media command or a trigger becomes exactly one of these service calls, and nothing else can, so a stolen web
//! session can't unlock a door through this server:
//!
//! - `media_player.*`: `play_pause` → `media_play_pause`, `next` → `media_next_track`, `previous` →
//!   `media_previous_track`, `volume` → `volume_set` with `volume_level` = `volume_pct` / 100;
//! - `script.*` → `script.turn_on`, `scene.*` → `scene.turn_on`, `automation.*` → `automation.trigger`,
//!   `button.*` → `button.press`, `input_button.*` → `input_button.press` (the device's trigger buttons, spec 6c);
//! - SEND TEST of the Speaker rest alarm (`POST /api/v1/ha/rest-alarm-test`): `media_player.*` →
//!   `media_player.play_media` of this server's own rest alarm sound (`/api/v1/sounds/…`) and nothing else, as an
//!   announcement, on every Alarm speaker in one call (`entity_id` a list);
//! - STOP TEST (`POST /api/v1/ha/rest-alarm-test/stop`): `media_player.*` → `media_player.media_stop`, one call.

use crate::slices::home_assistant::client::{EntityIds, ServiceCall, entity_domain};
use serde::Deserialize;
use serde_json::{Value, json};

/// A body of `POST /api/v1/ha/actions`.
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
#[serde(tag = "action", rename_all = "snake_case")]
pub enum WebAction {
    /// `volume_pct` is read only for `volume` (an integer 0–100); for the other commands any value is ignored.
    Media {
        entity_id: String,
        command: MediaCommand,
        #[serde(default)]
        volume_pct: Option<Value>,
    },
    Trigger {
        entity_id: String,
    },
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum MediaCommand {
    PlayPause,
    Next,
    Previous,
    Volume,
}

/// Why an action is refused.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ActionError {
    /// The entity is not of the action's domains, or not an entity id at all (422 `not_allowed`).
    NotAllowed,
    /// The body's values don't make a call: `volume` without a `volume_pct` that is an integer 0–100 (422
    /// `bad_action`).
    BadAction(&'static str),
    /// The rest alarm test's speakers are not 1 to `MAX_ALARM_SPEAKERS` ids, none twice (422 `bad_json`).
    BadIds,
}

/// The one service call `action` stands for (the allowlist). The entity id is checked first: one of another domain,
/// or malformed, is `NotAllowed` whatever the rest of the body says.
pub fn to_service_call(action: &WebAction) -> Result<ServiceCall, ActionError> {
    let (entity_id, domain, service, data) = match action {
        WebAction::Media {
            entity_id,
            command,
            volume_pct,
        } => {
            if entity_domain(entity_id) != Some("media_player") {
                return Err(ActionError::NotAllowed);
            }
            let (service, data) = match command {
                MediaCommand::PlayPause => ("media_play_pause", Value::Null),
                MediaCommand::Next => ("media_next_track", Value::Null),
                MediaCommand::Previous => ("media_previous_track", Value::Null),
                MediaCommand::Volume => {
                    let pct = volume_pct
                        .as_ref()
                        .and_then(Value::as_u64)
                        .filter(|p| *p <= 100)
                        .ok_or(ActionError::BadAction(
                            "volume needs volume_pct, an integer 0 to 100",
                        ))?;
                    ("volume_set", json!({"volume_level": pct as f64 / 100.0}))
                }
            };
            (entity_id, "media_player", service, data)
        }
        WebAction::Trigger { entity_id } => {
            let (domain, service) = match entity_domain(entity_id) {
                Some("script") => ("script", "turn_on"),
                Some("scene") => ("scene", "turn_on"),
                Some("automation") => ("automation", "trigger"),
                Some("button") => ("button", "press"),
                Some("input_button") => ("input_button", "press"),
                _ => return Err(ActionError::NotAllowed),
            };
            (entity_id, domain, service, Value::Null)
        }
    };
    Ok(ServiceCall {
        domain: domain.into(),
        service: service.into(),
        entity_id: entity_id.clone().into(),
        data,
    })
}

/// The most Alarm speakers a rest alarm names (GLOSSARY "Alarm speaker"; the record's `rest_alarm_speakers`).
pub const MAX_ALARM_SPEAKERS: usize = 8;

/// A body of `POST /api/v1/ha/rest-alarm-test`: the Alarm speakers, the sound and how long it rings (the page's
/// choices, saved or not). `entity_ids` wins; an older page's single `entity_id` is a list of one.
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct RestAlarmTest {
    #[serde(default)]
    pub entity_ids: Option<Vec<String>>,
    #[serde(default)]
    pub entity_id: Option<String>,
    pub sound: String,
    pub seconds: u32,
}

/// A body of `POST /api/v1/ha/rest-alarm-test/stop` (STOP TEST): the speakers the test plays on.
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct RestAlarmStop {
    pub entity_ids: Vec<String>,
}

/// 1 to `MAX_ALARM_SPEAKERS` ids, none twice (`BadIds`), each a media player (`NotAllowed`).
fn alarm_speakers(ids: &[String]) -> Result<EntityIds, ActionError> {
    let is_twice = ids.iter().enumerate().any(|(i, id)| ids[..i].contains(id));
    if ids.is_empty() || ids.len() > MAX_ALARM_SPEAKERS || is_twice {
        return Err(ActionError::BadIds);
    }
    if ids
        .iter()
        .any(|id| entity_domain(id) != Some("media_player"))
    {
        return Err(ActionError::NotAllowed);
    }
    Ok(EntityIds(ids.to_vec()))
}

/// STOP TEST's one `media_player.media_stop` on every speaker of the test, whatever they play (the owner asked to
/// stop; owner 2026-12-29 "Allow to also stop the send test while it is still running").
pub fn rest_alarm_stop_call(stop: &RestAlarmStop) -> Result<ServiceCall, ActionError> {
    Ok(ServiceCall {
        domain: "media_player".into(),
        service: "media_stop".into(),
        entity_id: alarm_speakers(&stop.entity_ids)?,
        data: Value::Null,
    })
}

/// The Speaker rest alarm's play_media of the sound at `base_url` (`WORKOUTD_PUBLIC_URL`, checked at start by
/// `config::parse_public_url`; never the request's Host), as the device sends it. The URL is built from the fixed
/// sound name and the number, never from the body's text.
pub fn rest_alarm_test_call(
    test: &RestAlarmTest,
    base_url: &str,
) -> Result<ServiceCall, ActionError> {
    let ids = match (&test.entity_ids, &test.entity_id) {
        (Some(ids), _) => alarm_speakers(ids)?,
        (None, Some(id)) => alarm_speakers(std::slice::from_ref(id))?,
        (None, None) => return Err(ActionError::BadIds),
    };
    // A fixed name (`sounds::SOUND_NAMES`), never the body's text.
    let sound = crate::slices::sounds::sound_name(&test.sound).ok_or(ActionError::BadAction(
        "sound is chime, pulse, bell or triple_beep",
    ))?;
    if !(1..=crate::slices::sounds::MAX_RING_S).contains(&test.seconds) {
        return Err(ActionError::BadAction("seconds is 1 to 30"));
    }
    let url = format!("{base_url}/api/v1/sounds/{sound}/{}.wav", test.seconds);
    Ok(ServiceCall {
        domain: "media_player".into(),
        service: "play_media".into(),
        entity_id: ids,
        data: json!({"media_content_id": url, "media_content_type": "music", "announce": true}),
    })
}
