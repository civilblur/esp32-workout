#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "home_assistant/model/entity_options.h"
#include "journal/model/record.h"
#include "shared/model/error.h"

namespace home_assistant {

// The seed's `ha_settings/main` (protocol/seed.json): a write of the settings goes there.
inline constexpr std::string_view kHaSettingsId = "9b136563f5e411d4799922166284d2b5";

// GLOSSARY "Rest alarm on Home Assistant": what Home Assistant does when a rest on the device runs out.
enum class HaRestAlarm { off, notify, speaker };

// GLOSSARY "Home Assistant settings": the `ha_settings` record. Of an entity only the id and name are kept.
struct HaSettings {
  std::optional<EntityOption> media_player;  // nullopt: none chosen, as for the two below
  // GLOSSARY "Playback control", "Volume control" (owner 2026-12-29): where play/pause, next and previous go, and
  // where the volume goes (whose level shows). nullopt: the media player (an older record has neither).
  std::optional<EntityOption> media_control;
  std::optional<EntityOption> media_volume;
  std::optional<EntityOption> presence_sensor;
  std::optional<EntityOption> reference_light;
  int32_t reference_max_pct = 70;
  std::optional<std::string> notify_action;  // "notify.<service>"
  bool auto_workout_music = false;
  HaRestAlarm ha_rest_alarm = HaRestAlarm::off;     // "off", "notify", "speaker"
  // GLOSSARY "Alarm speaker": where the Speaker rest alarm plays. nullopt: the media player.
  std::optional<EntityOption> rest_alarm_speaker;
  // Another text (a later web's): reads off, written back as it was until this device changes the choice.
  std::optional<std::string> unknown_ha_rest_alarm;
  // Other keys, kept as they were: an older record's `ha_rest_alarm_voice` (the Speaker spoke until 2026-12-28; it
  // plays the rest alarm sound now) is ignored and written back.
  std::string other_keys = "{}";

  // Of an entity only the id and name count: a picker's option also carries a state, which the record does not keep.
  bool operator==(const HaSettings& other) const;
};

// A record's `data`. protocol_invalid when it is not a JSON object; a key absent or of the wrong type reads as its
// default, an entity without an id as none, a reference max outside 1–100 as 70, a rest alarm not off / notify /
// speaker as off.
shared::Result<HaSettings> parse_ha_settings(std::string_view data);
std::string encode_ha_settings(const HaSettings& settings);  // empty when memory ran out

// The media entities in use (GLOSSARY "Media player", "Playback control", "Volume control"), as entity ids: the
// control and the volume each default to the player. No media player: all three empty (the controls come with it).
struct MediaEntityIds {
  std::string player;
  std::string control;
  std::string volume;

  bool operator==(const MediaEntityIds&) const = default;
};
MediaEntityIds to_media_entity_ids(const HaSettings& settings);

// The Alarm speaker in use: rest_alarm_speaker, else the media player; nullopt with neither.
std::optional<EntityOption> get_alarm_speaker(const HaSettings& settings);

// The settings the stored record holds (history::TrainingState::ha_settings); the defaults when there is none, it is
// hidden or its data does not parse.
HaSettings read_ha_settings(const std::optional<journal::Record>& record);

}  // namespace home_assistant
