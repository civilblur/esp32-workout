#pragma once

#include <cstdint>
#include <functional>
#include <utility>

namespace shared {

// A function queued onto the main loop.
using Job = std::function<void()>;

// Runs a job on the main loop after a delay. post_* is safe from any task.
class Scheduler {
 public:
  virtual ~Scheduler() = default;
  virtual void post_delayed_job(uint32_t delay_ms, Job job) = 0;
  void post_job(Job job) { post_delayed_job(0, std::move(job)); }
};

}  // namespace shared
