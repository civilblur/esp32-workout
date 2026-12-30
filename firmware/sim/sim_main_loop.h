#pragma once
// The simulator's main loop for the app scenarios: a shared::Scheduler on simulated time. An LVGL timer moves the time
// on with LVGL's tick (the window's real time, the headless run's frames) and runs the jobs that came due, so the
// app runs in the window and in the shots as on the device. A scenario sets itself up by moving the time on at once
// (advance_ms): an hour of the morning in a moment, its jobs run in order, nothing drawn in between.
#include <cstdint>
#include <vector>

#include "lvgl.h"
#include "shared/port/clock.h"
#include "shared/port/scheduler.h"

namespace sim {

class SimMainLoop final : public shared::Scheduler, public shared::Clock {
 public:
  static SimMainLoop& get();

  void post_delayed_job(uint32_t delay_ms, shared::Job job) override;
  // The uptime only: its wall clock was never set (demo::DemoSystemTime is the app's wall clock).
  int64_t get_unix_s() const override { return now_ms_ / 1000; }
  int64_t get_uptime_ms() const override { return now_ms_; }

  void start();                // the LVGL timer, once
  void advance_ms(int64_t ms);  // moves the time on, running the jobs as they come due
  bool run_one_due_job() { return run_next(now_ms_); }  // the first job due now only, the time kept; false: none
  void clear();                 // drops every pending job (the app stopped: they point into it)
  size_t get_pending_count() const { return pending_.size(); }

 private:
  struct Entry {
    int64_t due_ms;
    uint64_t order;
    shared::Job job;
  };
  void run_due();
  bool run_next(int64_t until_ms);  // runs the first job due by until_ms; false when there is none

  std::vector<Entry> pending_;
  int64_t now_ms_ = 0;
  uint64_t next_order_ = 0;
  lv_timer_t* timer_ = nullptr;
  uint32_t last_tick_ = 0;
};

}  // namespace sim
