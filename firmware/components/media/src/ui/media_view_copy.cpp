// make_media_view: see media/ui/media_view.h.
#include <algorithm>
#include <array>
#include <string_view>

#include "copy/copy.h"
#include "media/ui/media_view.h"

namespace media::ui {
namespace {

std::string word(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// "02:14"
std::string to_track_time(int32_t seconds) {
  const auto two = [](int32_t value) { return (value < 10 ? "0" : "") + std::to_string(value); };
  return two(seconds / 60) + ":" + two(seconds % 60);
}

// Why there is no player, in the song's place.
std::string make_off_text(MediaOff off) {
  switch (off) {
    case MediaOff::unreachable: return word(copy::CopyId::ha_cant_reach);
    case MediaOff::logged_out: return word(copy::CopyId::picker_log_in_first);
    case MediaOff::connecting: return word(copy::CopyId::ha_connecting);
    case MediaOff::unavailable: return word(copy::CopyId::ha_state_unavailable);
    case MediaOff::not_set_up: break;
  }
  return word(copy::CopyId::music_not_set_up);
}

}  // namespace

MediaView make_media_view(const MediaState& state, MediaOff off) {
  MediaView view;
  view.is_available = state.is_available;
  view.volume_label = word(copy::CopyId::volume);
  view.volume_pct = std::clamp<int32_t>(state.volume_pct, 0, 100);
  const int32_t duration = std::max<int32_t>(state.duration_s, 0);
  const int32_t position = std::clamp<int32_t>(state.position_s, 0, duration);
  view.position = to_track_time(position);
  view.duration = to_track_time(duration);
  view.position_permille = duration > 0 ? static_cast<int32_t>(int64_t{position} * 1000 / duration) : 0;
  const std::string percent = std::to_string(view.volume_pct);
  const std::array<std::string_view, 1> values{percent};
  view.volume = !state.has_volume ? word(copy::CopyId::no_value)
                : state.is_muted  ? word(copy::CopyId::volume_muted)
                                  : copy::format_copy(copy::CopyId::percent, copy::Language::en, values);
  view.volume_segments = state.has_volume ? (view.volume_pct + 5) / 10 : 0;
  if (!state.is_available) {
    view.unavailable = make_off_text(off);
    view.is_unavailable_warn = off == MediaOff::unreachable;
    view.position.clear();  // no numbers that would read as a player's
    view.duration.clear();
    view.volume.clear();
    view.volume_segments = 0;
    return view;
  }
  view.is_playing = state.is_playing;
  view.status = word(state.is_playing ? copy::CopyId::playing : copy::CopyId::paused);
  view.title = state.title;
  view.artist = state.artist;
  view.is_previous_shown = state.can_previous;
  view.can_step_volume = state.can_step_volume;
  view.is_volume_dim = state.is_muted || !state.can_step_volume;
  return view;
}

}  // namespace media::ui
