#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "shared/port/scheduler.h"

// A scheduler the test drives: jobs run only in run_due() / advance_ms(), in due-time then post order.
class FakeScheduler final : public shared::Scheduler {
 public:
  void post_delayed_job(uint32_t delay_ms, shared::Job job) override;
  void run_due();                 // runs the jobs due at the call's start; jobs they post wait for the next call
  void advance_ms(uint32_t ms);   // moves time forward, running jobs as they come due
  size_t get_pending_count() const { return pending_.size(); }
  uint64_t get_now_ms() const { return now_ms_; }
  bool has_due() const;                         // a job is due now
  std::optional<uint64_t> get_next_due_ms() const;  // the earliest job's due time; nothing when none is pending

 private:
  struct Entry {
    uint64_t due_ms;
    uint64_t order;
    shared::Job job;
  };
  std::vector<Entry> pending_;
  uint64_t now_ms_ = 0;
  uint64_t next_order_ = 0;
};
