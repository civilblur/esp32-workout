#pragma once
// What MUSIC and the media bar show of a MediaState (pure: src/ui/media_view_copy.cpp).
#include <cstdint>
#include <string>

#include "media/model/media_state.h"

namespace media::ui {

struct MediaView {
  bool is_available = false;  // else: the controls are disabled and `unavailable` shows
  bool is_playing = false;
  std::string status;  // "Playing" (in the accent) or "Paused" (dim)
  std::string title;   // the player's own words (MUSIC's title role upper-cases it; the media bar keeps it)
  std::string artist;
  std::string position;  // "02:14"; this, duration and volume are empty without a player
  std::string duration;  // "04:03"
  int32_t position_permille = 0;
  std::string volume_label;
  std::string volume;  // "45 %"
  int32_t volume_pct = 0;
  std::string unavailable;  // why there is nothing to control; empty when there is
};

MediaView make_media_view(const MediaState& state);

}  // namespace media::ui
