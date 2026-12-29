#pragma once
// The media port: the player behind MUSIC and the session's media bar. Main loop only; no call blocks (a source that
// talks to a network queues the command and tells on_changed when it knows more).
#include <cstdint>
#include <functional>

#include "media/model/media_state.h"

namespace media {

class MediaSource {
 public:
  virtual ~MediaSource() = default;

  virtual MediaState get_state() const = 0;
  virtual void play_pause() = 0;
  virtual void next() = 0;
  virtual void previous() = 0;
  // One step of the Volume control down or up (GLOSSARY "Volume buttons": its own step, no level sent).
  virtual void step_volume(bool is_up) = 0;

  // One slot, taken by the controller whose screen shows (chained to the holder before) and given back when it closes.
  // A source copies it before calling it: the holder may change in the call.
  std::function<void()> on_changed;
  // The position alone moved (get_state().position_s; a playing player's tick, a seek): what shows it moves its ring
  // without a redraw. One slot, as on_changed. A source that has no such tick tells on_changed instead.
  std::function<void(int32_t position_s)> on_position;
};

}  // namespace media
