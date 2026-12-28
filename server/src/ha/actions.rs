//! The web app's Home Assistant actions (plan 6e, `POST /api/v1/ha/actions`): the allowlist (spec 6e "Allowlist").
//! A media command or a trigger becomes exactly one of these service calls, and nothing else can, so a stolen web
//! session can't unlock a door through this server:
//!
//! - `media_player.*`: `play_pause` → `media_play_pause`, `next` → `media_next_track`, `previous` →
//!   `media_previous_track`, `volume` → `volume_set` with `volume_level` = `volume_pct` / 100;
//! - `script.*` → `script.turn_on`, `scene.*` → `scene.turn_on`, `automation.*` → `automation.trigger`,
//!   `button.*` → `button.press`, `input_button.*` → `input_button.press` (the device's trigger buttons, spec 6c).

use crate::ha::client::{ServiceCall, entity_domain};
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
        entity_id: entity_id.clone(),
        data,
    })
}
