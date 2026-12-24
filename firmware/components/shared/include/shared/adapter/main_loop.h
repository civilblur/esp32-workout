#pragma once
// The device's main loop (design "Tasks, cores and locking"): one FreeRTOS task on core 1, priority 4, 16 KB of
// internal stack, that runs every job (services, models, screens, NVS writes) in order, each under the LVGL lock, so a
// job may build or update screens. It is on the task watchdog and feeds it after each job; a job over 500 ms logs
// `slow job`. Device only; the simulator's is sim/sim_main_loop.cpp. Copied from esp32-music-display's
// shared/adapter/main_loop.cpp, as a shared::Scheduler.
#include <cstdint>

#include "shared/port/scheduler.h"

namespace shared {

inline constexpr uint32_t kMainLoopStackBytes = 16 * 1024;

// The loop's jobs since the last take_job_time: how many, their time together and the longest (each under the LVGL
// lock, so while one runs the screen is not drawn).
struct JobTime {
  uint32_t job_count = 0;
  uint32_t busy_ms = 0;
  uint32_t longest_ms = 0;
};

class MainLoop final : public Scheduler {
 public:
  // Starts the task once (a second call does nothing). Jobs posted before the start run once it has started.
  void start();
  // Any task: an esp_timer hands a delayed job to the loop when it is due.
  void post_delayed_job(uint32_t delay_ms, Job job) override;
  // The loop's stack never used so far, in bytes (the health line); 0 before the start.
  uint32_t get_unused_stack_bytes() const;
  // Any task: the jobs' time since the last call (the first: since the start), then starts counting again.
  JobTime take_job_time();
};

}  // namespace shared
