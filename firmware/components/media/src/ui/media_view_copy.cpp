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

}  // namespace

MediaView make_media_view(const MediaState& state) {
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
  view.volume = copy::format_copy(copy::CopyId::percent, copy::Language::en, values);
  if (!state.is_available) {
    view.unavailable = word(copy::CopyId::music_not_set_up);
    view.position.clear();  // no numbers that would read as a player's
    view.duration.clear();
    view.volume.clear();
    return view;
  }
  view.is_playing = state.is_playing;
  view.status = word(state.is_playing ? copy::CopyId::playing : copy::CopyId::paused);
  view.title = state.title;
  view.artist = state.artist;
  return view;
}

}  // namespace media::ui
