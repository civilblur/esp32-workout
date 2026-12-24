#include "sim_main_loop.h"

#include <algorithm>
#include <utility>

namespace sim {
namespace {

constexpr uint32_t kTimerPeriodMs = 10;
constexpr int32_t kMaxJobsPerRun = 100'000;  // a job that keeps posting itself at once must not hang the window

}  // namespace

SimMainLoop& SimMainLoop::get() {
  static SimMainLoop loop;
  return loop;
}

void SimMainLoop::post_delayed_job(uint32_t delay_ms, shared::Job job) {
  pending_.push_back({now_ms_ + static_cast<int64_t>(delay_ms), next_order_++, std::move(job)});
}

void SimMainLoop::start() {
  if (timer_ != nullptr) return;
  last_tick_ = lv_tick_get();
  timer_ = lv_timer_create(
      [](lv_timer_t* timer) {
        auto* loop = static_cast<SimMainLoop*>(lv_timer_get_user_data(timer));
        const uint32_t elapsed = lv_tick_elaps(loop->last_tick_);
        loop->last_tick_ = lv_tick_get();
        loop->now_ms_ += elapsed;
        loop->run_due();
      },
      kTimerPeriodMs, this);
}

bool SimMainLoop::run_next(int64_t until_ms) {
  const auto next = std::ranges::min_element(pending_, [](const Entry& a, const Entry& b) {
    return a.due_ms != b.due_ms ? a.due_ms < b.due_ms : a.order < b.order;
  });
  if (next == pending_.end() || next->due_ms > until_ms) return false;
  now_ms_ = std::max(now_ms_, next->due_ms);
  shared::Job job = std::move(next->job);
  pending_.erase(next);
  job();
  return true;
}

void SimMainLoop::run_due() {
  for (int32_t count = 0; count < kMaxJobsPerRun && run_next(now_ms_); ++count) {
  }
}

void SimMainLoop::advance_ms(int64_t ms) {
  const int64_t until_ms = now_ms_ + ms;
  for (int32_t count = 0; count < kMaxJobsPerRun * 100 && run_next(until_ms); ++count) {
  }
  now_ms_ = until_ms;
  last_tick_ = lv_tick_get();  // the LVGL timer goes on from here, not from before the jump
}

void SimMainLoop::clear() { pending_.clear(); }

}  // namespace sim
