// HaStatsWatch: see app/service/ha_stats_watch.h.
#include "app/service/ha_stats_watch.h"

#include <utility>

#include "copy/copy.h"
#include "history/model/ha_stats.h"

namespace app {
namespace {

constexpr int64_t kMinuteMs = 60'000;

}  // namespace

HaStatsWatch::HaStatsWatch(HaStatsWatchPorts ports, reminder::HaStatsSender& sender)
    : ports_(std::move(ports)), sender_(sender) {}

HaStatsWatch::~HaStatsWatch() {
  *alive_ = false;
  sender_.make_stats = {};
  sender_.on_stats_refused = {};
  sender_.log = {};
}

void HaStatsWatch::start() {
  sender_.make_stats = [this] {
    return history::make_ha_stats(ports_.get_state(), ports_.record_time(),
                                  copy::get_copy(copy::CopyId::ha_sensor_last_session, copy::Language::en),
                                  copy::get_copy(copy::CopyId::ha_sensor_week, copy::Language::en));
  };
  sender_.on_stats_refused = ports_.on_stats_refused;
  sender_.log = ports_.log;
  sender_.on_session_changed();  // connected before the first HOME: the stats waited for make_stats
  post_tick();
}

void HaStatsWatch::refresh() { sender_.on_session_changed(); }

// On every wall-clock minute (a new week starts on one).
void HaStatsWatch::post_tick() {
  const int64_t now_ms = ports_.record_time().unix_ms;
  const int64_t wait_ms = kMinuteMs - (now_ms % kMinuteMs + kMinuteMs) % kMinuteMs;
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms),
                                    [this, alive = std::weak_ptr<bool>(alive_), tick = ++tick_] {
                                      if (alive.expired() || tick != tick_) return;
                                      // A new week, or the clock set (no store change): the week sensor follows.
                                      sender_.on_session_changed();
                                      post_tick();
                                    });
}

}  // namespace app
