#pragma once
// A made-up media player, for the simulator and host tests: three songs, the first playing at 2:14 at 45 %. While it
// plays the position moves each second (on_changed tells), and a song's end starts the next. The scheduler must
// outlive it; a tick left on the scheduler after it is freed does nothing.
#include <cstddef>
#include <cstdint>
#include <memory>

#include "media/port/media_source.h"
#include "shared/port/scheduler.h"

namespace demo {

class DemoMediaSource final : public media::MediaSource {
 public:
  explicit DemoMediaSource(shared::Scheduler& scheduler);

  media::MediaState get_state() const override;
  void play_pause() override;
  void next() override;
  void previous() override;
  void step_volume(bool is_up) override;  // 10 % a step, as Home Assistant's default

 private:
  void skip(size_t songs);
  void tick();
  void post_tick();
  void tell();

  shared::Scheduler& scheduler_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  size_t song_ = 0;
  int32_t position_s_ = 134;
  int32_t volume_pct_ = 45;
  bool is_playing_ = true;
};

}  // namespace demo
