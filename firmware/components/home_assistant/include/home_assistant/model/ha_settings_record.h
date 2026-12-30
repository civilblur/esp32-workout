#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
  // GLOSSARY "Volume level" (owner 2026-12-29, NERV OS's "level"): whose level the volume shows. nullopt: the volume
  // control's (and so, that empty too, the media player's).
  std::optional<EntityOption> media_volume_level;
  std::optional<EntityOption> presence_sensor;
  std::optional<EntityOption> reference_light;
  int32_t reference_max_pct = 70;
  std::optional<std::string> notify_action;  // "notify.<service>"
  bool auto_workout_music = false;
  HaRestAlarm ha_rest_alarm = HaRestAlarm::off;     // "off", "notify", "speaker"
  // GLOSSARY "Alarm speaker": where the Speaker rest alarm plays, every one at once (owner 2026-12-29), at most
  // kMaxAlarmSpeakers, no entity twice. Empty: the media player.
  std::vector<EntityOption> rest_alarm_speakers;
  // Another text (a later web's): reads off, written back as it was until this device changes the choice.
  std::optional<std::string> unknown_ha_rest_alarm;
  // Other keys, kept as they were: an older record's `ha_rest_alarm_voice` (the Speaker spoke until 2026-12-28; it
  // plays the rest alarm sound now) is ignored and written back.
  std::string other_keys = "{}";

  // Of an entity only the id and name count: a picker's option also carries a state, which the record does not keep.
  bool operator==(const HaSettings& other) const;
};

// The most Alarm speakers a record holds (protocol/README.md `rest_alarm_speakers`).
inline constexpr size_t kMaxAlarmSpeakers = 8;

// A record's `data`. protocol_invalid when it is not a JSON object; a key absent or of the wrong type reads as its
// default, an entity without an id as none, a reference max outside 1–100 as 70, a rest alarm not off / notify /
// speaker as off. The Alarm speakers: `rest_alarm_speakers` (a list; entries without an id, an id again and those past
// kMaxAlarmSpeakers left out), else an older record's single `rest_alarm_speaker` as a list of one. Written: the list,
// and `rest_alarm_speaker` its first entry or null, for a board or web from before.
shared::Result<HaSettings> parse_ha_settings(std::string_view data);
std::string encode_ha_settings(const HaSettings& settings);  // empty when memory ran out

// An entity id a media call may name: `media_player.` and an object id of [a-z0-9_]+, at most kMaxEntityIdBytes in
// all. Anything else ("all", a comma list, another domain) would act on other entities or every player.
inline constexpr size_t kMaxEntityIdBytes = 255;
bool is_media_player_id(std::string_view entity_id);

// The media entities in use (GLOSSARY "Media player", "Playback control", "Volume control", "Volume level"), as entity
// ids: the control and the volume each default to the player, the level to the volume. No media player: all three empty (the controls come with it).
// Checked here, at use (the record keeps what it holds, written back as it came): an id that is not
// is_media_player_id counts as not set.
struct MediaEntityIds {
  std::string player;
  std::string control;
  std::string volume;  // what a volume slide sets
  std::string level;   // whose level the volume bar shows

  bool operator==(const MediaEntityIds&) const = default;
};
MediaEntityIds to_media_entity_ids(const HaSettings& settings);
// A media player is set and usable (is_media_player_id): the music controls exist.
inline bool has_media_player(const HaSettings& settings) { return !to_media_entity_ids(settings).player.empty(); }

// The Alarm speakers in use: the chosen ones that are usable (is_media_player_id, as above), else the media player;
// empty with neither.
std::vector<EntityOption> get_alarm_speakers(const HaSettings& settings);
// Their entity ids, in the same order.
std::vector<std::string> get_alarm_speaker_ids(const HaSettings& settings);

// The settings the stored record holds (history::TrainingState::ha_settings); the defaults when there is none, it is
// hidden or its data does not parse.
HaSettings read_ha_settings(const std::optional<journal::Record>& record);

}  // namespace home_assistant
