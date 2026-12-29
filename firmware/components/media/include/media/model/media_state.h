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
  // The volume shown: the Volume level's (GLOSSARY "Volume level"), only as reported.
  int32_t volume_pct = 0;  // 0..100
  bool has_volume = false;  // a level is reported; false: "–"
  bool is_muted = false;
  bool can_previous = false;     // the player takes previous()
  bool can_step_volume = false;  // the Volume control takes step_volume() (GLOSSARY "Volume buttons")

  bool operator==(const MediaState&) const = default;
};

}  // namespace media
