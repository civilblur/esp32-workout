// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/media_player_mapping.h at a4cb6b61; changed: own neutral types instead of media_source; no covers, artwork paths or volume entities
#pragma once

// Home Assistant's media player: its state and attributes → the neutral types below, and the media_player service calls
// for the commands and the volume.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "home_assistant/model/entity_table.h"
#include "home_assistant/model/ws_protocol.h"

namespace home_assistant {

// MediaPlayerEntityFeature bits in `supported_features`. VOLUME_SET (Home Assistant then steps volume_level itself)
// or VOLUME_STEP (the device steps) let volume_up / volume_down work; PREVIOUS_TRACK media_previous_track.
inline constexpr uint32_t kVolumeSetFeature = 4;
inline constexpr uint32_t kPreviousTrackFeature = 16;
inline constexpr uint32_t kVolumeStepFeature = 1024;

enum class PlaybackState { playing, paused, idle, off, unavailable };

enum class PlaybackCommand { play_pause, next_track, previous_track };

enum class VolumeCommand { down, up };

// What the media player is playing. A duration of 0 means unknown.
struct NowPlaying {
  PlaybackState state = PlaybackState::idle;
  std::string title;
  std::string artist;
  std::string player_name;
  double position_s = 0.0;
  double duration_s = 0.0;
  int64_t position_updated_at_s = 0;  // Unix seconds; 0 = unknown
};

// The volume the player reports: the level and mute shown, and whether the volume can change.
struct VolumeState {
  std::optional<uint8_t> level_pct{};  // 0..100; nullopt = not reported (e.g. while off)
  bool is_muted = false;
  bool can_step = false;     // a step can be sent
  bool can_set = false;      // a level can be sent
  bool is_reported = false;  // made from a report; false: still loading

  bool operator==(const VolumeState&) const = default;
};

// State → PlaybackState: playing|buffering → playing, paused → paused, idle|on → idle, off|standby → off, anything
// else → unavailable. title = media_title; artist = media_artist, else media_album_artist; player_name = friendly_name, else
// entity_id. Position fields from media_position, media_duration and media_position_updated_at; missing or malformed
// values stay 0.
NowPlaying make_now_playing(const EntityState& entity);

// ISO 8601 date-time with an offset (`2026-11-13T10:00:00.123456+00:00`, `…Z`, `…+02:00`) → Unix seconds.
// Fractions of a second are dropped. No offset or anything malformed gives nullopt.
std::optional<int64_t> parse_iso8601_utc(std::string_view text);

// The media_player service for `command` on `entity_id` (media_play_pause, media_next_track, media_previous_track).
ServiceCall make_playback_call(std::string_view entity_id, PlaybackCommand command);

// Next on a media player gone idle or off does nothing (no queue playing): play goes first (media_play,
// make_play_call) and next once it plays, within kNextAfterPlayMs (owner, 2026-11-25).
bool is_play_before_next(PlaybackState state);
ServiceCall make_play_call(std::string_view entity_id);
// homeassistant.update_entity: Home Assistant refreshes the entity now (integrations that poll their device).
ServiceCall make_update_call(std::string_view entity_id);
inline constexpr int64_t kNextAfterPlayMs = 10'000;

// Whether supported_features has kPreviousTrackFeature.
bool can_previous_track(const EntityState& entity);

// volume_level (clamped to 0..1, rounded to a whole percent), is_volume_muted ("true"), and can_step: the state is not
// unavailable or unknown and supported_features has a volume bit. Missing or malformed values: nullopt / false.
VolumeState make_volume_state(const EntityState& entity);

// media_player.volume_down / media_player.volume_up on entity_id. Home Assistant steps by the entity's volume_step
// (10 % by default), through volume_set when the device has no step of its own.
ServiceCall make_volume_call(std::string_view entity_id, VolumeCommand command);

// media_player.volume_set on entity_id at level_pct (as volume_level 0..1).
ServiceCall make_volume_set_call(std::string_view entity_id, uint8_t level_pct);

}  // namespace home_assistant
