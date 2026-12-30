#pragma once
// The rest alarm on Home Assistant's rules and request bodies (GLOSSARY "Rest alarm on Home Assistant", "Rest alarm"):
// what a choice still needs, the message (its words from the copy table), the sound the Speaker plays and its URL on
// the workout server, and the bodies of notify, play_media (an announcement, ruling R53) and media_stop. Pure.
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "home_assistant/model/ha_settings_record.h"

namespace home_assistant {

// What the choice needs and the records (or the board) lack: Notify a notify action; Speaker a Media player, then a
// sound (rest_alarm, the `settings` record's, not "off"), then the server's address (has_server: the board knows one),
// where the player fetches the sound. Off lacks nothing.
enum class RestAlarmMissing { none, notify_action, speaker, sound, server };  // speaker: no Alarm speaker, no Media player
RestAlarmMissing get_rest_alarm_missing(const HaSettings& settings, bool has_server, std::string_view rest_alarm);

// What one alarm says and plays: Notify's message, the Speaker's sound and how long it rings.
struct RestAlarmCall {
  std::string message;     // make_rest_alarm_message
  std::string rest_alarm;  // the `settings` record's rest_alarm as stored (history::get_rest_alarm)
  int32_t stop_s = 10;     // Alarm stops after (settings.rest_alarm_stop_s)
};

// The sounds the Speaker plays (GLOSSARY "Rest alarm"; the server's /api/v1/sounds names).
enum class RestAlarmSound { chime, pulse, bell, triple_beep };
// The record's rest_alarm as the Speaker plays it; absent or unknown is Chime, as the web reads it. "off": no sound
// (get_rest_alarm_missing says so; nothing is sent).
inline constexpr std::string_view kRestAlarmOff = "off";
RestAlarmSound get_speaker_sound(std::string_view rest_alarm);
std::string_view to_sound_name(RestAlarmSound sound);        // "chime", "pulse", "bell", "triple_beep"
// How long the sound file rings: Alarm stops after (5, 10 or 30 s); a value outside 1–30, never given, rings the
// longest, 30 s.
inline constexpr int32_t kLongestRingS = 30;
int32_t get_ring_seconds(int32_t stop_s);
// SEND TEST rings this long, never longer than Alarm stops after (owner 2026-12-29: "keep the test short only then
// like 3s or so, so that I don't feel the need to actually stop it"). The server's file holds the whole rings that fit
// (the first when none does); the rest alarm itself keeps Alarm stops after.
inline constexpr int32_t kTestRingS = 3;
int32_t get_test_ring_seconds(int32_t stop_s);
// <server>/api/v1/sounds/<sound>/<seconds>.wav, server_url as server_sync::to_base_url gives it
// ("http://192.168.8.178:8787").
std::string make_sound_url(std::string_view server_url, RestAlarmSound sound, int32_t ring_s);

// `Rest over. Shoulder press, set 2.`: the exercise and the number of the set to do next.
std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number);

// media_player.play_media's body: the players (one: its id; several: the list, Home Assistant plays on each), that
// id, media_content_type music, announce true. Empty when memory ran out or with no player.
std::string encode_announce_body(std::span<const std::string> player_entity_ids, std::string_view media_content_id);
std::string encode_announce_body(std::string_view player_entity_id, std::string_view media_content_id);
// {"entity_id": the player, or the list} (media_player.media_stop). Empty when memory ran out or with none.
std::string encode_entity_body(std::span<const std::string> entity_ids);
std::string encode_entity_body(std::string_view entity_id);
// A media_content_id a player reports while it plays the rest alarm sound: a URL with the server's sounds path.
bool is_announcement_id(std::string_view media_content_id);

}  // namespace home_assistant
