#pragma once
// The rest alarm on Home Assistant's rules and request bodies (GLOSSARY "Rest alarm on Home Assistant", "Voice"):
// what a choice still needs, the message (its words from the copy table), and the bodies of notify, play_media (an
// announcement, ruling R53) and media_stop. Pure.
#include <cstdint>
#include <string>
#include <string_view>

#include "home_assistant/model/ha_settings_record.h"

namespace home_assistant {

// What the choice needs and the record lacks: Notify a notify action, Speaker a Music player and then a voice. Off
// lacks nothing.
enum class RestAlarmMissing { none, notify_action, media_player, voice };
RestAlarmMissing get_rest_alarm_missing(const HaSettings& settings);

// `Rest over. Shoulder press, set 2.`: the exercise and the number of the set to do next.
std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number);

// media-source://tts/<voice>?message=<the message, percent-encoded (RFC 3986 unreserved kept)>.
std::string encode_tts_media_id(std::string_view voice_entity_id, std::string_view message);
// media_player.play_media's body: the player, that id, media_content_type music, announce true. Empty when memory ran
// out.
std::string encode_announce_body(std::string_view player_entity_id, std::string_view media_content_id);
// {"entity_id": the player} (media_player.media_stop). Empty when memory ran out.
std::string encode_entity_body(std::string_view entity_id);
// A media_content_id a player reports while it plays a text-to-speech announcement: the media-source id sent, or the
// URL Home Assistant resolved it to (…/api/tts_proxy/…).
bool is_announcement_id(std::string_view media_content_id);

}  // namespace home_assistant
