#include "home_assistant/model/ha_settings_record.h"

#include <utility>

#include "journal/model/record_data.h"

namespace home_assistant {
namespace {

std::optional<EntityOption> parse_entity(const shared::Json& item) {
  const auto entity_id = shared::get_json_string(item.get(), "entity_id");
  if (!entity_id || entity_id->empty()) return std::nullopt;
  const auto name = shared::get_json_string(item.get(), "name");
  EntityOption entity;
  entity.entity_id = *entity_id;
  if (name) entity.name = *name;
  return entity;
}

// Null when memory runs out: DataWriter::add then refuses the whole record.
shared::Json make_entity(const std::optional<EntityOption>& entity) {
  if (!entity) return shared::Json{cJSON_CreateNull()};
  shared::Json item{cJSON_CreateObject()};
  const bool is_complete = item && cJSON_AddStringToObject(item.get(), "entity_id", entity->entity_id.c_str()) &&
                           cJSON_AddStringToObject(item.get(), "name", entity->name.c_str());
  return is_complete ? std::move(item) : nullptr;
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

bool is_same_entity(const std::optional<EntityOption>& a, const std::optional<EntityOption>& b) {
  if (!a || !b) return a.has_value() == b.has_value();
  return a->entity_id == b->entity_id && a->name == b->name;
}

}  // namespace

bool HaSettings::operator==(const HaSettings& other) const {
  return is_same_entity(media_player, other.media_player) && is_same_entity(presence_sensor, other.presence_sensor) &&
         is_same_entity(reference_light, other.reference_light) && reference_max_pct == other.reference_max_pct &&
         notify_action == other.notify_action && auto_workout_music == other.auto_workout_music &&
         ha_rest_alarm == other.ha_rest_alarm && unknown_ha_rest_alarm == other.unknown_ha_rest_alarm &&
         is_same_entity(ha_rest_alarm_voice, other.ha_rest_alarm_voice) &&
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
  settings.ha_rest_alarm_voice = parse_entity(data->take("ha_rest_alarm_voice"));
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
  data.add("ha_rest_alarm_voice", make_entity(settings.ha_rest_alarm_voice));
  return data.finish(settings.other_keys);
}

HaSettings read_ha_settings(const std::optional<journal::Record>& record) {
  if (!record || record->is_hidden) return {};
  shared::Result<HaSettings> settings = parse_ha_settings(record->data);
  if (!settings) return {};
  return std::move(*settings);
}

}  // namespace home_assistant
