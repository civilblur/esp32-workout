#pragma once
// No player: the device's source until Home Assistant is connected (plan 6).
#include <cstdint>

#include "media/port/media_source.h"

namespace media {

class NoMediaSource final : public MediaSource {
 public:
  MediaState get_state() const override { return {}; }
  void play_pause() override {}
  void next() override {}
  void previous() override {}
  void set_volume(int32_t) override {}
};

}  // namespace media
