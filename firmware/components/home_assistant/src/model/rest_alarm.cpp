// The rest alarm's rules and bodies: see home_assistant/model/rest_alarm.h.
#include "home_assistant/model/rest_alarm.h"

#include <array>

#include "cJSON.h"
#include "copy/copy.h"
#include "shared/model/json.h"

namespace home_assistant {
namespace {

constexpr std::string_view kTtsSourcePrefix = "media-source://tts/";
constexpr std::string_view kTtsProxyPath = "/api/tts_proxy/";

bool is_unreserved(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
         c == '_' || c == '~';
}

}  // namespace

RestAlarmMissing get_rest_alarm_missing(const HaSettings& settings) {
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::off: return RestAlarmMissing::none;
    case HaRestAlarm::notify:
      return settings.notify_action ? RestAlarmMissing::none : RestAlarmMissing::notify_action;
    case HaRestAlarm::speaker:
      if (!settings.media_player) return RestAlarmMissing::media_player;
      return settings.ha_rest_alarm_voice ? RestAlarmMissing::none : RestAlarmMissing::voice;
  }
  return RestAlarmMissing::none;
}

std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number) {
  const std::string number = std::to_string(set_number);
  const std::array<std::string_view, 2> values{exercise_name, number};
  return copy::format_copy(copy::CopyId::rest_alarm_message, copy::Language::en, values);
}

std::string encode_tts_media_id(std::string_view voice_entity_id, std::string_view message) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string id(kTtsSourcePrefix);
  id.append(voice_entity_id);
  id.append("?message=");
  for (const char c : message) {
    if (is_unreserved(c)) {
      id.push_back(c);
      continue;
    }
    const auto byte = static_cast<unsigned char>(c);
    id.push_back('%');
    id.push_back(kHex[byte >> 4]);
    id.push_back(kHex[byte & 0x0F]);
  }
  return id;
}

std::string encode_announce_body(std::string_view player_entity_id, std::string_view media_content_id) {
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  const bool is_complete =
      cJSON_AddStringToObject(root.get(), "entity_id", std::string(player_entity_id).c_str()) != nullptr &&
      cJSON_AddStringToObject(root.get(), "media_content_id", std::string(media_content_id).c_str()) != nullptr &&
      cJSON_AddStringToObject(root.get(), "media_content_type", "music") != nullptr &&
      cJSON_AddBoolToObject(root.get(), "announce", true) != nullptr;
  return is_complete ? shared::to_json_text(*root) : std::string();
}

std::string encode_entity_body(std::string_view entity_id) {
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  if (cJSON_AddStringToObject(root.get(), "entity_id", std::string(entity_id).c_str()) == nullptr) return {};
  return shared::to_json_text(*root);
}

bool is_announcement_id(std::string_view media_content_id) {
  return media_content_id.starts_with(kTtsSourcePrefix) || media_content_id.find(kTtsProxyPath) != std::string::npos;
}

}  // namespace home_assistant
