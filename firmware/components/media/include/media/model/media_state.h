#pragma once
// What the music controls show of a media player (GLOSSARY "Media player").
#include <cstdint>
#include <string>

namespace media {

struct MediaState {
  bool is_available = false;  // there is a player to control
  std::string title;
  std::string artist;
  bool is_playing = false;
  int32_t position_s = 0;
  int32_t duration_s = 0;
  int32_t volume_pct = 0;  // 0..100
  bool can_previous = false;    // the player takes previous()
  bool can_set_volume = false;  // the player takes set_volume()

  bool operator==(const MediaState&) const = default;
};

}  // namespace media
