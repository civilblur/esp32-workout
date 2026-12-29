#pragma once
// When the device asks reminder::HaStatsSender to post the stats sensors (REQUIREMENTS T7): at start, at every store
// change and every wall-clock minute (a new week, the clock set: no store change; the sender posts only a body that
// changed). AppController holds one from the first HOME. The reminder and heads-up no longer go to Home Assistant
// (owner 2026-12-28: the board's reminder takeover, app/service/reminder_takeover.h).
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

#include "history/model/training_state.h"
#include "journal/model/record_time.h"
#include "reminder/service/ha_stats_sender.h"
#include "shared/port/scheduler.h"

namespace app {

struct HaStatsWatchPorts {
  std::function<const history::TrainingState&()> get_state;
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;
  std::function<void()> on_stats_refused = {};  // the Home Assistant page says so
  std::function<void(std::string_view)> log = {};
};

class HaStatsWatch {
 public:
  HaStatsWatch(HaStatsWatchPorts ports, reminder::HaStatsSender& sender);
  ~HaStatsWatch();  // gives the sender's slots back
  HaStatsWatch(const HaStatsWatch&) = delete;
  HaStatsWatch& operator=(const HaStatsWatch&) = delete;

  void start();    // the sender's slots, the stats, the ticks
  void refresh();  // a store change

 private:
  void post_tick();

  HaStatsWatchPorts ports_;
  reminder::HaStatsSender& sender_;
  uint32_t tick_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace app
