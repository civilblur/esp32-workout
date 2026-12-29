#pragma once
// Holding the media port's on_changed and on_position slots (media::MediaSource): taken chained to the holder before,
// given back to it. Also what the media controls do on a port.
// Holds are given back newest first: give_back restores the holder before, dropping any that took the slot since.
#include <cstdint>
#include <functional>
#include <utility>

#include "media/port/media_source.h"
#include "media/ui/music_screen.h"

namespace app::ui {

class MediaSlotHold {
 public:
  explicit MediaSlotHold(media::MediaSource& source) : source_(source) {}
  ~MediaSlotHold() { give_back(); }
  MediaSlotHold(const MediaSlotHold&) = delete;
  MediaSlotHold& operator=(const MediaSlotHold&) = delete;

  // Each runs after the holder before's; both must be safe to call once their owner is gone. on_position may be
  // empty: the position then goes on to the holder before alone.
  void take(std::function<void()> on_changed, std::function<void(int32_t)> on_position = {}) {
    if (is_held_) return;
    is_held_ = true;
    previous_ = source_.on_changed;
    previous_position_ = source_.on_position;
    source_.on_changed = [previous = previous_, on_changed = std::move(on_changed)] {
      if (previous) previous();
      on_changed();
    };
    if (on_position) {
      source_.on_position = [previous = previous_position_, on_position = std::move(on_position)](int32_t position_s) {
        if (previous) previous(position_s);
        on_position(position_s);
      };
    }
  }
  void give_back() {
    if (!is_held_) return;
    is_held_ = false;
    source_.on_changed = std::move(previous_);
    source_.on_position = std::move(previous_position_);
  }

 private:
  media::MediaSource& source_;
  std::function<void()> previous_;
  std::function<void(int32_t)> previous_position_;
  bool is_held_ = false;
};

// The controls' taps on the port. The source outlives every screen.
inline media::ui::MediaActions make_media_actions(media::MediaSource& source) {
  media::MediaSource* port = &source;
  return {.on_play_pause = [port] { port->play_pause(); },
          .on_previous = [port] { port->previous(); },
          .on_next = [port] { port->next(); },
          .on_volume_step = [port](bool is_up) { port->step_volume(is_up); }};
}

}  // namespace app::ui
