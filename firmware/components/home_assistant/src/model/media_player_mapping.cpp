// Copied from esp32-music-display components/home_assistant/src/model/media_player_mapping.cpp at a4cb6b61; changed: own neutral types instead of media_source; no covers, artwork paths or volume entities
#include "home_assistant/model/media_player_mapping.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>

namespace home_assistant {

namespace {

constexpr int64_t kSecondsPerDay = 86400;

// Exactly `count` decimal digits at `index`; moves `index` past them.
std::optional<int> parse_digits(std::string_view text, std::size_t& index, std::size_t count) {
  if (index + count > text.size()) return std::nullopt;
  int value = 0;
  for (std::size_t end = index + count; index < end; ++index) {
    const char digit = text[index];
    if (digit < '0' || digit > '9') return std::nullopt;
    value = value * 10 + (digit - '0');
  }
  return value;
}

// True and moves `index` past it when `text[index]` is one of `separators`.
bool parse_separator(std::string_view text, std::size_t& index, std::string_view separators) {
  if (index >= text.size() || separators.find(text[index]) == std::string_view::npos) return false;
  ++index;
  return true;
}

// The offset east of UTC in seconds: `Z`, `±HH:MM` or `±HHMM`, ending the text.
std::optional<int64_t> parse_utc_offset_s(std::string_view text, std::size_t& index) {
  if (parse_separator(text, index, "Zz")) return index == text.size() ? std::optional<int64_t>{0} : std::nullopt;
  if (index >= text.size()) return std::nullopt;
  const int sign = text[index] == '-' ? -1 : 1;
  if (!parse_separator(text, index, "+-")) return std::nullopt;
  const auto hours = parse_digits(text, index, 2);
  parse_separator(text, index, ":");
  const auto minutes = parse_digits(text, index, 2);
  if (!hours || !minutes || *hours > 23 || *minutes > 59 || index != text.size()) return std::nullopt;
  return sign * (int64_t{*hours} * 3600 + int64_t{*minutes} * 60);
}

// A number attribute (its JSON text) → seconds; 0 when absent or malformed.
double parse_seconds(std::string_view text) {
  if (text.empty()) return 0.0;
  const std::string copy{text};
  char* end = nullptr;
  const double value = std::strtod(copy.c_str(), &end);
  return end == copy.c_str() + copy.size() && std::isfinite(value) ? value : 0.0;
}

PlaybackState to_playback_state(std::string_view state) {
  if (state == "playing" || state == "buffering") return PlaybackState::playing;
  if (state == "paused") return PlaybackState::paused;
  if (state == "idle" || state == "on") return PlaybackState::idle;
  if (state == "off" || state == "standby") return PlaybackState::off;
  return PlaybackState::unavailable;
}

uint32_t get_feature_bits(const EntityState& entity) {
  const std::optional<double> features = parse_entity_number(get_entity_attribute(entity, "supported_features"));
  return features && *features >= 0 ? static_cast<uint32_t>(*features) : 0U;
}

}  // namespace

NowPlaying make_now_playing(const EntityState& entity) {
  NowPlaying now_playing;
  now_playing.state = to_playback_state(entity.state);
  now_playing.title = get_entity_attribute(entity, "media_title");
  const std::string_view artist = get_entity_attribute(entity, "media_artist");
  now_playing.artist = artist.empty() ? get_entity_attribute(entity, "media_album_artist") : artist;
  const std::string_view friendly_name = get_entity_attribute(entity, "friendly_name");
  now_playing.player_name = friendly_name.empty() ? std::string_view{entity.entity_id} : friendly_name;
  now_playing.position_s = parse_seconds(get_entity_attribute(entity, "media_position"));
  now_playing.duration_s = parse_seconds(get_entity_attribute(entity, "media_duration"));
  now_playing.position_updated_at_s =
      parse_iso8601_utc(get_entity_attribute(entity, "media_position_updated_at")).value_or(0);
  return now_playing;
}

ServiceCall make_playback_call(std::string_view entity_id, PlaybackCommand command) {
  const char* service = command == PlaybackCommand::play_pause      ? "media_play_pause"
                        : command == PlaybackCommand::previous_track ? "media_previous_track"
                                                                     : "media_next_track";
  return {"media_player", service, std::string{entity_id}};
}

bool is_play_before_next(PlaybackState state) { return state == PlaybackState::idle || state == PlaybackState::off; }

ServiceCall make_play_call(std::string_view entity_id) { return {"media_player", "media_play", std::string{entity_id}}; }

ServiceCall make_update_call(std::string_view entity_id) {
  return {"homeassistant", "update_entity", std::string{entity_id}};
}

bool can_previous_track(const EntityState& entity) { return (get_feature_bits(entity) & kPreviousTrackFeature) != 0; }

std::optional<int64_t> parse_iso8601_utc(std::string_view text) {
  std::size_t index = 0;
  const auto year = parse_digits(text, index, 4);
  if (!year || !parse_separator(text, index, "-")) return std::nullopt;
  const auto month = parse_digits(text, index, 2);
  if (!month || !parse_separator(text, index, "-")) return std::nullopt;
  const auto day = parse_digits(text, index, 2);
  if (!day || !parse_separator(text, index, "Tt ")) return std::nullopt;
  const auto hour = parse_digits(text, index, 2);
  if (!hour || !parse_separator(text, index, ":")) return std::nullopt;
  const auto minute = parse_digits(text, index, 2);
  if (!minute || !parse_separator(text, index, ":")) return std::nullopt;
  const auto second = parse_digits(text, index, 2);
  if (!second || *hour > 23 || *minute > 59 || *second > 59) return std::nullopt;

  if (parse_separator(text, index, ".")) {
    const std::size_t fraction_start = index;
    while (index < text.size() && text[index] >= '0' && text[index] <= '9') ++index;
    if (index == fraction_start) return std::nullopt;
  }
  const auto offset_s = parse_utc_offset_s(text, index);
  if (!offset_s) return std::nullopt;

  const std::chrono::year_month_day date{std::chrono::year{*year}, std::chrono::month{static_cast<unsigned>(*month)},
                                         std::chrono::day{static_cast<unsigned>(*day)}};
  if (!date.ok()) return std::nullopt;
  const int64_t days = std::chrono::sys_days{date}.time_since_epoch().count();
  return days * kSecondsPerDay + int64_t{*hour} * 3600 + int64_t{*minute} * 60 + *second - *offset_s;
}

VolumeState make_volume_state(const EntityState& entity) {
  VolumeState volume{.is_reported = true};
  if (const std::optional<double> level = parse_entity_number(get_entity_attribute(entity, "volume_level"))) {
    volume.level_pct = static_cast<uint8_t>(std::lround(std::clamp(*level, 0.0, 1.0) * 100.0));
  }
  volume.is_muted = get_entity_attribute(entity, "is_volume_muted") == "true";
  const uint32_t feature_bits = get_feature_bits(entity);
  const bool is_available = entity.state != "unavailable" && entity.state != "unknown" && !entity.state.empty();
  volume.can_step = is_available && (feature_bits & (kVolumeSetFeature | kVolumeStepFeature)) != 0;
  volume.can_set = is_available && (feature_bits & kVolumeSetFeature) != 0;
  return volume;
}

ServiceCall make_volume_call(std::string_view entity_id, VolumeCommand command) {
  return {"media_player", command == VolumeCommand::up ? "volume_up" : "volume_down", std::string{entity_id}};
}

ServiceCall make_volume_set_call(std::string_view entity_id, uint8_t level_pct) {
  return {"media_player", "volume_set", std::string{entity_id}, "volume_level", level_pct / 100.0};
}

}  // namespace home_assistant
