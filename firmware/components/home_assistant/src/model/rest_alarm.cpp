// The rest alarm's rules and bodies: see home_assistant/model/rest_alarm.h.
#include "home_assistant/model/rest_alarm.h"

#include <algorithm>
#include <array>
#include <span>

#include "cJSON.h"
#include "copy/copy.h"
#include "shared/model/json.h"

namespace home_assistant {
namespace {

constexpr std::string_view kSoundsPath = "/api/v1/sounds/";

struct SoundName {
  RestAlarmSound sound;
  std::string_view name;
};
constexpr std::array<SoundName, 4> kSoundNames{{{RestAlarmSound::chime, "chime"},
                                                {RestAlarmSound::pulse, "pulse"},
                                                {RestAlarmSound::bell, "bell"},
                                                {RestAlarmSound::triple_beep, "triple_beep"}}};

// "entity_id": the one id as a text, several as a list (Home Assistant takes both). False when memory ran out.
bool add_entity_ids(cJSON* root, std::span<const std::string> entity_ids) {
  if (entity_ids.size() == 1) return cJSON_AddStringToObject(root, "entity_id", entity_ids.front().c_str()) != nullptr;
  cJSON* list = cJSON_AddArrayToObject(root, "entity_id");
  if (list == nullptr) return false;
  for (const std::string& id : entity_ids) {
    cJSON* item = cJSON_CreateString(id.c_str());
    if (item == nullptr || !cJSON_AddItemToArray(list, item)) {
      cJSON_Delete(item);
      return false;
    }
  }
  return true;
}

}  // namespace

RestAlarmMissing get_rest_alarm_missing(const HaSettings& settings, bool has_server, std::string_view rest_alarm) {
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::off: return RestAlarmMissing::none;
    case HaRestAlarm::notify:
      return settings.notify_action ? RestAlarmMissing::none : RestAlarmMissing::notify_action;
    case HaRestAlarm::speaker:
      if (get_alarm_speakers(settings).empty()) return RestAlarmMissing::speaker;
      if (rest_alarm == kRestAlarmOff) return RestAlarmMissing::sound;
      return has_server ? RestAlarmMissing::none : RestAlarmMissing::server;
  }
  return RestAlarmMissing::none;
}

RestAlarmSound get_speaker_sound(std::string_view rest_alarm) {
  for (const SoundName& known : kSoundNames) {
    if (known.name == rest_alarm) return known.sound;
  }
  return RestAlarmSound::chime;
}

std::string_view to_sound_name(RestAlarmSound sound) {
  for (const SoundName& known : kSoundNames) {
    if (known.sound == sound) return known.name;
  }
  return kSoundNames[0].name;
}

int32_t get_ring_seconds(int32_t stop_s) { return stop_s >= 1 && stop_s <= kLongestRingS ? stop_s : kLongestRingS; }

int32_t get_test_ring_seconds(int32_t stop_s) { return std::min(get_ring_seconds(stop_s), kTestRingS); }

std::string make_sound_url(std::string_view server_url, RestAlarmSound sound, int32_t ring_s) {
  std::string url(server_url);
  while (!url.empty() && url.back() == '/') url.pop_back();
  url.append(kSoundsPath);
  url.append(to_sound_name(sound));
  url.push_back('/');
  url.append(std::to_string(get_ring_seconds(ring_s)));
  url.append(".wav");
  return url;
}

std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number) {
  const std::string number = std::to_string(set_number);
  const std::array<std::string_view, 2> values{exercise_name, number};
  return copy::format_copy(copy::CopyId::rest_alarm_message, copy::Language::en, values);
}

std::string encode_announce_body(std::span<const std::string> player_entity_ids, std::string_view media_content_id) {
  if (player_entity_ids.empty()) return {};
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  const bool is_complete =
      add_entity_ids(root.get(), player_entity_ids) &&
      cJSON_AddStringToObject(root.get(), "media_content_id", std::string(media_content_id).c_str()) != nullptr &&
      cJSON_AddStringToObject(root.get(), "media_content_type", "music") != nullptr &&
      cJSON_AddBoolToObject(root.get(), "announce", true) != nullptr;
  return is_complete ? shared::to_json_text(*root) : std::string();
}

std::string encode_announce_body(std::string_view player_entity_id, std::string_view media_content_id) {
  const std::array<std::string, 1> ids{std::string(player_entity_id)};
  return encode_announce_body(ids, media_content_id);
}

std::string encode_entity_body(std::span<const std::string> entity_ids) {
  if (entity_ids.empty()) return {};
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  if (!add_entity_ids(root.get(), entity_ids)) return {};
  return shared::to_json_text(*root);
}

std::string encode_entity_body(std::string_view entity_id) {
  const std::array<std::string, 1> ids{std::string(entity_id)};
  return encode_entity_body(ids);
}

bool is_announcement_id(std::string_view media_content_id) {
  return media_content_id.find(kSoundsPath) != std::string::npos && media_content_id.ends_with(".wav");
}

}  // namespace home_assistant
