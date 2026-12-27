#pragma once
// A screen's trigger taps (internal to the app slice; GLOSSARY "Trigger tap"): runs a tapped trigger button through
// TriggerService and keeps what the screen shows of it: sending until Home Assistant answers (no second tap meanwhile),
// then done for kTapDoneMs or failed for kTapFailedMs, then nothing. Home Assistant not connected: failed at once with
// why (logged out, or unreachable), nothing sent. Nothing shows done before the answer. MUSIC and the session screen
// each hold one. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include "home_assistant/service/ha_service.h"
#include "shared/port/scheduler.h"
#include "trigger/model/trigger_record.h"
#include "trigger/service/trigger_service.h"
#include "trigger/ui/trigger_views.h"

namespace app::ui {

class TriggerTaps {
 public:
  // on_change: what the tap shows changed (never inside tap's own call: the screen may be drawing the tapped button).
  TriggerTaps(trigger::TriggerService& service, const ::home_assistant::HaService& home_assistant,
              shared::Scheduler& scheduler, std::function<void()> on_change)
      : service_(service), home_assistant_(home_assistant), scheduler_(scheduler), on_change_(std::move(on_change)) {}
  ~TriggerTaps() { *alive_ = false; }
  TriggerTaps(const TriggerTaps&) = delete;
  TriggerTaps& operator=(const TriggerTaps&) = delete;

  const trigger::ui::TriggerTapState& get_state() const { return state_; }

  void tap(const trigger::TriggerButton& button) {
    if (state_.phase == media::ui::TriggerTap::sending) return;  // one at a time: the answer comes first
    const uint32_t count = ++tap_count_;
    state_ = {.id = button.id, .phase = media::ui::TriggerTap::sending};
    if (const std::optional<shared::Error> error = trigger::ui::get_offline_tap_error(home_assistant_.get_status())) {
      finish(count, std::unexpected(*error));
      return;
    }
    service_.run(button, [this, alive = std::weak_ptr<bool>(alive_), count](shared::Result<void> result) {
      if (!alive.expired()) finish(count, result);
    });
    tell();
  }

 private:
  // From the main loop: the answer may come inside run's own call.
  void finish(uint32_t count, shared::Result<void> result) {
    scheduler_.post_job([this, alive = std::weak_ptr<bool>(alive_), count, result] {
      if (alive.expired() || count != tap_count_) return;
      state_.phase = result ? media::ui::TriggerTap::done : media::ui::TriggerTap::failed;
      if (!result) state_.error = result.error();
      tell();
      const uint32_t shown_ms = result ? trigger::ui::kTapDoneMs : trigger::ui::kTapFailedMs;
      scheduler_.post_delayed_job(shown_ms, [this, alive, count] {
        if (alive.expired() || count != tap_count_) return;
        state_ = {};
        tell();
      });
    });
  }

  void tell() {
    scheduler_.post_job([this, alive = std::weak_ptr<bool>(alive_)] {
      if (!alive.expired() && on_change_) on_change_();
    });
  }

  trigger::TriggerService& service_;
  const ::home_assistant::HaService& home_assistant_;
  shared::Scheduler& scheduler_;
  std::function<void()> on_change_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  trigger::ui::TriggerTapState state_;
  uint32_t tap_count_ = 0;
};

}  // namespace app::ui
