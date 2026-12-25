#pragma once
// Holding the media port's one on_changed slot (media::MediaSource): taken chained to the holder before, given back
// to it. Also what the media controls do on a port.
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

  // on_changed runs after the holder before; it must be safe to call once its owner is gone.
  void take(std::function<void()> on_changed) {
    if (is_held_) return;
    is_held_ = true;
    previous_ = source_.on_changed;
    source_.on_changed = [previous = previous_, on_changed = std::move(on_changed)] {
      if (previous) previous();
      on_changed();
    };
  }
  void give_back() {
    if (!is_held_) return;
    is_held_ = false;
    source_.on_changed = std::move(previous_);
  }

 private:
  media::MediaSource& source_;
  std::function<void()> previous_;
  bool is_held_ = false;
};

// The controls' taps on the port. The source outlives every screen.
inline media::ui::MediaActions make_media_actions(media::MediaSource& source) {
  media::MediaSource* port = &source;
  return {.on_play_pause = [port] { port->play_pause(); },
          .on_previous = [port] { port->previous(); },
          .on_next = [port] { port->next(); },
          .on_volume = [port](int32_t pct) { port->set_volume(pct); }};
}

}  // namespace app::ui
