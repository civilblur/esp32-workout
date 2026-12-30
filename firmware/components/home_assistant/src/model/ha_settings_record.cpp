#include "home_assistant/model/ha_settings_record.h"

#include <algorithm>
#include <utility>

#include "journal/model/record_data.h"

namespace home_assistant {
namespace {

std::optional<EntityOption> parse_entity(const cJSON* item) {
  const auto entity_id = shared::get_json_string(item, "entity_id");
  if (!entity_id || entity_id->empty()) return std::nullopt;
  const auto name = shared::get_json_string(item, "name");
  EntityOption entity;
  entity.entity_id = *entity_id;
  if (name) entity.name = *name;
  return entity;
}

std::optional<EntityOption> parse_entity(const shared::Json& item) { return parse_entity(item.get()); }

// The Alarm speakers: the list, else an older record's single speaker (both keys are taken: neither is an other key).
std::vector<EntityOption> parse_speakers(shared::Json list, shared::Json single) {
  std::vector<EntityOption> speakers;
  if (list && cJSON_IsArray(list.get())) {
    const cJSON* item = nullptr;
    cJSON_ArrayForEach(item, list.get()) {
      if (speakers.size() == kMaxAlarmSpeakers) break;
      std::optional<EntityOption> entity = parse_entity(item);
      if (!entity) continue;
      const bool is_again = std::ranges::any_of(
          speakers, [&entity](const EntityOption& held) { return held.entity_id == entity->entity_id; });
      if (!is_again) speakers.push_back(std::move(*entity));
    }
    return speakers;
  }
  if (std::optional<EntityOption> entity = parse_entity(single)) speakers.push_back(std::move(*entity));
  return speakers;
}

// Null when memory runs out: DataWriter::add then refuses the whole record.
shared::Json make_entity(const std::optional<EntityOption>& entity) {
  if (!entity) return shared::Json{cJSON_CreateNull()};
  shared::Json item{cJSON_CreateObject()};
  const bool is_complete = item && cJSON_AddStringToObject(item.get(), "entity_id", entity->entity_id.c_str()) &&
                           cJSON_AddStringToObject(item.get(), "name", entity->name.c_str());
  return is_complete ? std::move(item) : nullptr;
}

shared::Json make_entities(const std::vector<EntityOption>& entities) {
  shared::Json list{cJSON_CreateArray()};
  if (!list) return nullptr;
  for (const EntityOption& entity : entities) {
    shared::Json item = make_entity(entity);
    if (!item || !cJSON_AddItemToArray(list.get(), item.get())) return nullptr;
    item.release();  // the list owns it now
  }
  return list;
}

constexpr std::string_view kRestAlarmOff = "off";
constexpr std::string_view kRestAlarmNotify = "notify";
constexpr std::string_view kRestAlarmSpeaker = "speaker";

HaRestAlarm parse_rest_alarm(const std::optional<std::string>& text) {
  if (text == kRestAlarmNotify) return HaRestAlarm::notify;
  if (text == kRestAlarmSpeaker) return HaRestAlarm::speaker;
  return HaRestAlarm::off;
}

std::string_view to_rest_alarm_text(HaRestAlarm alarm) {
  switch (alarm) {
    case HaRestAlarm::notify: return kRestAlarmNotify;
    case HaRestAlarm::speaker: return kRestAlarmSpeaker;
    case HaRestAlarm::off: break;
  }
  return kRestAlarmOff;
}

}  // namespace

bool HaSettings::operator==(const HaSettings& other) const {
  return is_same_entity(media_player, other.media_player) && is_same_entity(media_control, other.media_control) &&
         is_same_entity(media_volume, other.media_volume) &&
         is_same_entity(media_volume_level, other.media_volume_level) &&
         std::ranges::equal(rest_alarm_speakers, other.rest_alarm_speakers,
                            [](const EntityOption& a, const EntityOption& b) {
                              return a.entity_id == b.entity_id && a.name == b.name;
                            }) &&
         is_same_entity(presence_sensor, other.presence_sensor) &&
         is_same_entity(reference_light, other.reference_light) && reference_max_pct == other.reference_max_pct &&
         notify_action == other.notify_action && auto_workout_music == other.auto_workout_music &&
         ha_rest_alarm == other.ha_rest_alarm && unknown_ha_rest_alarm == other.unknown_ha_rest_alarm &&
         other_keys == other.other_keys;
}

shared::Result<HaSettings> parse_ha_settings(std::string_view data_text) {
  journal::Record record;
  record.kind = journal::RecordKind::ha_settings;
  record.data = data_text;
  auto data = journal::DataReader::open(record, journal::RecordKind::ha_settings);
  if (!data) return std::unexpected(data.error());

  HaSettings settings;
  settings.media_player = parse_entity(data->take("media_player"));
  settings.media_control = parse_entity(data->take("media_control"));
  settings.media_volume = parse_entity(data->take("media_volume"));
  settings.media_volume_level = parse_entity(data->take("media_volume_level"));
  settings.presence_sensor = parse_entity(data->take("presence_sensor"));
  settings.reference_light = parse_entity(data->take("reference_light"));
  const auto max_pct = data->take_int("reference_max_pct");
  if (max_pct && *max_pct >= 1 && *max_pct <= 100) settings.reference_max_pct = *max_pct;
  auto notify_action = data->take_string("notify_action");
  if (notify_action && !notify_action->empty()) settings.notify_action = std::move(notify_action);
  settings.auto_workout_music = data->take_bool("auto_workout_music").value_or(false);
  const std::optional<std::string> rest_alarm = data->take_string("ha_rest_alarm");
  settings.ha_rest_alarm = parse_rest_alarm(rest_alarm);
  if (rest_alarm && *rest_alarm != to_rest_alarm_text(settings.ha_rest_alarm)) {
    settings.unknown_ha_rest_alarm = rest_alarm;  // reads off, written back as it was
  }
  shared::Json single = data->take("rest_alarm_speaker");
  settings.rest_alarm_speakers = parse_speakers(data->take("rest_alarm_speakers"), std::move(single));
  settings.other_keys = data->take_rest();
  return settings;
}

std::string encode_ha_settings(const HaSettings& settings) {
  journal::DataWriter data;
  data.add("media_player", make_entity(settings.media_player));
  data.add("presence_sensor", make_entity(settings.presence_sensor));
  data.add("reference_light", make_entity(settings.reference_light));
  data.add_int("reference_max_pct", settings.reference_max_pct);
  data.add_text_or_null("notify_action", settings.notify_action.value_or(""));
  data.add_bool("auto_workout_music", settings.auto_workout_music);
  const std::string rest_alarm(to_rest_alarm_text(settings.ha_rest_alarm));
  data.add_string("ha_rest_alarm", settings.unknown_ha_rest_alarm.value_or(rest_alarm));
  // The keys after the seed's (2026-12-29): an older record gains them as null, which reads as the media player.
  data.add("media_control", make_entity(settings.media_control));
  data.add("media_volume", make_entity(settings.media_volume));
  data.add("media_volume_level", make_entity(settings.media_volume_level));
  // One speaker for a board or web from before (2026-12-29), then the list.
  std::optional<EntityOption> first;
  if (!settings.rest_alarm_speakers.empty()) first = settings.rest_alarm_speakers.front();
  data.add("rest_alarm_speaker", make_entity(first));
  data.add("rest_alarm_speakers", make_entities(settings.rest_alarm_speakers));
  return data.finish(settings.other_keys);
}

bool is_media_player_id(std::string_view entity_id) {
  constexpr std::string_view kPrefix = "media_player.";
  if (entity_id.size() > kMaxEntityIdBytes || !entity_id.starts_with(kPrefix)) return false;
  const std::string_view object = entity_id.substr(kPrefix.size());
  if (object.empty()) return false;
  for (const char character : object) {
    const bool is_ok = (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                       character == '_';
    if (!is_ok) return false;
  }
  return true;
}

namespace {

bool is_usable(const std::optional<EntityOption>& entity) {
  return entity && is_media_player_id(entity->entity_id);
}

}  // namespace

MediaEntityIds to_media_entity_ids(const HaSettings& settings) {
  if (!is_usable(settings.media_player)) return {};
  const std::string player(settings.media_player->entity_id);
  const auto or_player = [&player](const std::optional<EntityOption>& entity) {
    return is_usable(entity) ? std::string(entity->entity_id) : player;
  };
  std::string volume = or_player(settings.media_volume);
  // The Volume level (owner 2026-12-29): empty, the Volume control's own level, as before it existed.
  std::string level = is_usable(settings.media_volume_level) ? std::string(settings.media_volume_level->entity_id) : volume;
  return {.player = player,
          .control = or_player(settings.media_control),
          .volume = std::move(volume),
          .level = std::move(level)};
}

std::vector<EntityOption> get_alarm_speakers(const HaSettings& settings) {
  std::vector<EntityOption> speakers;
  for (const EntityOption& speaker : settings.rest_alarm_speakers) {
    if (is_media_player_id(speaker.entity_id)) speakers.push_back(speaker);
  }
  if (speakers.empty() && is_usable(settings.media_player)) speakers.push_back(*settings.media_player);
  return speakers;
}

std::vector<std::string> get_alarm_speaker_ids(const HaSettings& settings) {
  std::vector<std::string> ids;
  for (const EntityOption& speaker : get_alarm_speakers(settings)) ids.emplace_back(speaker.entity_id);
  return ids;
}

HaSettings read_ha_settings(const std::optional<journal::Record>& record) {
  if (!record || record->is_hidden) return {};
  shared::Result<HaSettings> settings = parse_ha_settings(record->data);
  if (!settings) return {};
  return std::move(*settings);
}

}  // namespace home_assistant
