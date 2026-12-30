//! The watched entity states from `subscribe_entities`' compressed messages (`"a"` add, `"c"` change with `"+"` and
//! `"-"`, `"r"` remove), by NERV OS's `entity_table` rules (ported, not copied), trimmed per domain and diffed so only
//! a real change of the trimmed state goes out.

use serde_json::{Map, Value};
use std::collections::HashMap;

/// The media player attributes the web app shows; the state is its own field.
pub const MEDIA_PLAYER_ATTRIBUTES: [&str; 6] = [
    "media_title",
    "media_artist",
    "media_duration",
    "media_position",
    "media_position_updated_at",
    "volume_level",
];

/// The light attributes the web's relative brightness reads (GLOSSARY "Web relative brightness"): its level 0–255 and
/// whether it can be dimmed at all.
pub const LIGHT_ATTRIBUTES: [&str; 2] = ["brightness", "supported_color_modes"];

/// One entity as Home Assistant last described it (all its attributes).
#[derive(Debug, Clone, Default, PartialEq)]
struct Entity {
    state: String,
    attributes: Map<String, Value>,
}

/// What goes out for one entity: its state and its trimmed attributes.
#[derive(Debug, Clone, PartialEq)]
pub struct Trimmed {
    pub entity_id: String,
    pub state: String,
    pub attributes: Value,
}

/// The states of one subscription. A new subscription starts a new table, so its first state always goes out. Only
/// the watched entities are kept: anything else an event names is dropped and never sent (ruling R26).
#[derive(Debug, Default)]
pub struct EntityTable {
    /// The entities kept (the media player, its volume control and volume level when others, the relative brightness
    /// light; empty: none).
    watched: Vec<String>,
    entities: HashMap<String, Entity>,
    /// The trimmed state last sent per entity.
    sent: HashMap<String, Trimmed>,
}

impl EntityTable {
    /// A table that keeps only `watched` (none when empty).
    pub fn watching(watched: Vec<String>) -> EntityTable {
        EntityTable {
            watched,
            ..EntityTable::default()
        }
    }

    /// Applies one `subscribe_entities` event; returns the trimmed states of the watched entities that really changed.
    /// An event that isn't an object, or names only other entities, changes nothing.
    pub fn apply(&mut self, event: &Value) -> Vec<Trimmed> {
        let Some(event) = event.as_object() else {
            return Vec::new();
        };
        let watched = self.watched.clone();
        let mut touched: Vec<String> = Vec::new();
        if let Some(added) = event.get("a").and_then(Value::as_object) {
            for (id, compressed) in added
                .iter()
                .filter(|(id, _)| watched.iter().any(|w| w == *id))
            {
                let mut entity = Entity::default();
                apply_compressed(&mut entity, compressed);
                self.entities.insert(id.clone(), entity);
                touched.push(id.clone());
            }
        }
        if let Some(changed) = event.get("c").and_then(Value::as_object) {
            for (id, change) in changed
                .iter()
                .filter(|(id, _)| watched.iter().any(|w| w == *id))
            {
                let entity = self.entities.entry(id.clone()).or_default();
                if let Some(plus) = change.get("+") {
                    apply_compressed(entity, plus);
                }
                if let Some(gone) = change
                    .get("-")
                    .and_then(|m| m.get("a"))
                    .and_then(Value::as_array)
                {
                    for name in gone.iter().filter_map(Value::as_str) {
                        entity.attributes.remove(name);
                    }
                }
                touched.push(id.clone());
            }
        }
        if let Some(removed) = event.get("r").and_then(Value::as_array) {
            for id in removed.iter().filter_map(Value::as_str) {
                // Nothing goes out for a removed entity; if it comes back, its state goes out again.
                self.entities.remove(id);
                self.sent.remove(id);
                touched.retain(|t| t != id);
            }
        }
        touched.dedup();
        let mut out = Vec::new();
        for id in touched {
            let Some(entity) = self.entities.get(&id) else {
                continue;
            };
            let next = trim(&id, entity);
            if self.sent.get(&id) != Some(&next) {
                self.sent.insert(id, next.clone());
                out.push(next);
            }
        }
        out
    }
}

/// `{"s": state, "a": {attributes}}` on top of `entity` (other keys, such as times and context, are ignored).
fn apply_compressed(entity: &mut Entity, compressed: &Value) {
    if let Some(state) = compressed.get("s").and_then(Value::as_str) {
        entity.state = state.to_string();
    }
    if let Some(attributes) = compressed.get("a").and_then(Value::as_object) {
        for (k, v) in attributes {
            entity.attributes.insert(k.clone(), v.clone());
        }
    }
}

/// The attributes kept per domain: a media player keeps `MEDIA_PLAYER_ATTRIBUTES`, a light `LIGHT_ATTRIBUTES`; any
/// other domain none.
fn trim(entity_id: &str, entity: &Entity) -> Trimmed {
    let keep: &[&str] = match entity_id.split_once('.').map(|(d, _)| d) {
        Some("media_player") => &MEDIA_PLAYER_ATTRIBUTES,
        Some("light") => &LIGHT_ATTRIBUTES,
        _ => &[],
    };
    let attributes: Map<String, Value> = keep
        .iter()
        .filter_map(|k| {
            entity
                .attributes
                .get(*k)
                .map(|v| (k.to_string(), v.clone()))
        })
        .collect();
    Trimmed {
        entity_id: entity_id.to_string(),
        state: entity.state.clone(),
        attributes: Value::Object(attributes),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    const MP: &str = "media_player.kitchen";

    /// Ruling R26: only the watched entity is kept and sent; an event that names another emits nothing.
    #[test]
    fn other_entities_are_dropped() {
        let mut t = EntityTable::watching(vec![MP.into()]);
        let other = json!({"a": {"light.desk": {"s": "on"}, "media_player.other": {"s": "playing"}},
            "c": {"media_player.office": {"+": {"s": "paused"}}}});
        assert!(t.apply(&other).is_empty());
        let out = t.apply(&json!({"a": {MP: {"s": "idle"}, "light.desk": {"s": "off"}}}));
        assert_eq!(out.len(), 1);
        assert_eq!(out[0].entity_id, MP);
        assert!(
            EntityTable::watching(Vec::new())
                .apply(&json!({"a": {MP: {"s": "idle"}}}))
                .is_empty()
        );
    }

    #[test]
    fn add_then_change_then_same_again() {
        let mut t = EntityTable::watching(vec![MP.into()]);
        let out = t.apply(
            &json!({"a": {MP: {"s": "playing", "a": {"media_title": "Song",
            "friendly_name": "Kitchen", "entity_picture": "/x"}, "lc": 1.0}}}),
        );
        assert_eq!(out.len(), 1);
        assert_eq!(out[0].state, "playing");
        assert_eq!(out[0].attributes, json!({"media_title": "Song"}));
        // Only an attribute that isn't kept: nothing.
        assert!(
            t.apply(&json!({"c": {MP: {"+": {"a": {"friendly_name": "K2"}, "lu": 2.0}}}}))
                .is_empty()
        );
        // The same state again: nothing.
        assert!(
            t.apply(&json!({"c": {MP: {"+": {"s": "playing"}}}}))
                .is_empty()
        );
        let out = t.apply(&json!({"c": {MP: {"+": {"s": "paused"}, "-": {"a": ["media_title"]}}}}));
        assert_eq!(out[0].state, "paused");
        assert_eq!(out[0].attributes, json!({}));
    }

    #[test]
    fn removed_then_added_goes_out_again() {
        let mut t = EntityTable::watching(vec![MP.into()]);
        let add = json!({"a": {MP: {"s": "idle"}}});
        assert_eq!(t.apply(&add).len(), 1);
        assert!(t.apply(&json!({"r": [MP]})).is_empty());
        assert_eq!(t.apply(&add).len(), 1);
    }

    /// The media player and its volume control (owner 2026-12-29): both kept, each sent on its own change.
    #[test]
    fn two_watched_entities_each_go_out() {
        const AMP: &str = "media_player.amp";
        let mut t = EntityTable::watching(vec![MP.into(), AMP.into()]);
        let out = t.apply(
            &json!({"a": {MP: {"s": "playing"}, AMP: {"s": "on", "a": {"volume_level": 0.3}},
            "media_player.other": {"s": "idle"}}}),
        );
        let mut ids: Vec<&str> = out.iter().map(|s| s.entity_id.as_str()).collect();
        ids.sort();
        assert_eq!(ids, vec![AMP, MP]);
        let out = t.apply(&json!({"c": {AMP: {"+": {"a": {"volume_level": 0.5}}}}}));
        assert_eq!(out.len(), 1);
        assert_eq!(out[0].entity_id, AMP);
        assert_eq!(out[0].attributes, json!({"volume_level": 0.5}));
    }

    #[test]
    fn other_domains_keep_no_attributes() {
        let mut t = EntityTable::watching(vec!["binary_sensor.door".into()]);
        let out = t.apply(
            &json!({"a": {"binary_sensor.door": {"s": "on", "a": {"device_class": "door"}}}}),
        );
        assert_eq!(out[0].attributes, json!({}));
    }

    /// The web's relative brightness reads a light's level and whether it dims; nothing else of it goes out.
    #[test]
    fn a_light_keeps_its_brightness_and_color_modes() {
        let mut t = EntityTable::watching(vec!["light.desk".into()]);
        let out = t.apply(
            &json!({"a": {"light.desk": {"s": "on", "a": {"brightness": 3,
            "supported_color_modes": ["brightness"], "friendly_name": "Desk"}}}}),
        );
        assert_eq!(
            out[0].attributes,
            json!({"brightness": 3, "supported_color_modes": ["brightness"]})
        );
    }
}
