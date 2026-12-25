#include "fakes/fake_scheduler.h"

#include <algorithm>
#include <utility>

void FakeScheduler::post_delayed_job(uint32_t delay_ms, shared::Job job) {
  pending_.push_back({now_ms_ + delay_ms, next_order_++, std::move(job)});
}

void FakeScheduler::run_due() {
  // Only the jobs due now: a job posted meanwhile waits for the next call (as for the next loop turn on the device).
  std::vector<Entry> due;
  for (size_t i = 0; i < pending_.size();) {
    if (pending_[i].due_ms <= now_ms_) {
      due.push_back(std::move(pending_[i]));
      pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
    } else {
      ++i;
    }
  }
  std::sort(due.begin(), due.end(), [](const Entry& a, const Entry& b) {
    return a.due_ms != b.due_ms ? a.due_ms < b.due_ms : a.order < b.order;
  });
  for (Entry& entry : due) entry.job();
}

void FakeScheduler::advance_ms(uint32_t ms) {
  // Each due time runs once; a job re-posting itself with no delay runs again on the next call, never in a loop here.
  const uint64_t target = now_ms_ + ms;
  run_due();
  for (;;) {
    uint64_t next_due = UINT64_MAX;
    for (const Entry& entry : pending_) {
      if (entry.due_ms > now_ms_ && entry.due_ms <= target && entry.due_ms < next_due) next_due = entry.due_ms;
    }
    if (next_due == UINT64_MAX) break;
    now_ms_ = next_due;
    run_due();
  }
  now_ms_ = target;
}

bool FakeScheduler::has_due() const {
  return std::any_of(pending_.begin(), pending_.end(), [this](const Entry& entry) { return entry.due_ms <= now_ms_; });
}

std::optional<uint64_t> FakeScheduler::get_next_due_ms() const {
  std::optional<uint64_t> next;
  for (const Entry& entry : pending_) {
    if (!next || entry.due_ms < *next) next = entry.due_ms;
  }
  return next;
}
