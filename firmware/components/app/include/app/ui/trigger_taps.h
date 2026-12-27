#pragma once
// A screen's trigger taps (the app slice's screens; GLOSSARY "Trigger tap"; no LVGL, so the host tests drive it): runs
// a tapped trigger button through TriggerService and keeps what the screen shows of each button's tap: sending until
// Home Assistant answers (no second tap on that button meanwhile; the others still send), then done for kTapDoneMs or
// failed for kTapFailedMs, then nothing. Home Assistant not connected: failed at once with why (logged out, or
// unreachable), nothing sent. Nothing shows done before the answer. A run started elsewhere (auto workout music, R44)
// shows the same way through show_sending and show_answer. MUSIC and the session screen each hold one. Runs on the main
// loop.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "home_assistant/port/ha_connection.h"
#include "shared/port/scheduler.h"
#include "trigger/model/trigger_record.h"
#include "trigger/service/trigger_service.h"
#include "trigger/ui/trigger_views.h"

namespace app::ui {

class TriggerTaps {
 public:
  // on_change: what a tap shows changed (never inside tap's own call: the screen may be drawing the tapped button).
  TriggerTaps(trigger::TriggerService& service, const ::home_assistant::HaConnection& home_assistant,
              shared::Scheduler& scheduler, std::function<void()> on_change)
      : service_(service), home_assistant_(home_assistant), scheduler_(scheduler), on_change_(std::move(on_change)) {}
  ~TriggerTaps() { *alive_ = false; }
  TriggerTaps(const TriggerTaps&) = delete;
  TriggerTaps& operator=(const TriggerTaps&) = delete;

  // One per button that shows a tap, the latest last.
  std::vector<trigger::ui::TriggerTapState> get_states() const {
    std::vector<trigger::ui::TriggerTapState> states;
    for (const Entry& entry : entries_) states.push_back(entry.state);
    return states;
  }
  // The button's tap; none: idle.
  trigger::ui::TriggerTapState get_state(const journal::RecordId& id) const {
    const Entry* entry = find(id);
    return entry != nullptr ? entry->state : trigger::ui::TriggerTapState{};
  }

  void tap(const trigger::TriggerButton& button) {
    const Entry* entry = find(button.id);
    if (entry != nullptr && entry->state.phase == media::ui::TriggerTap::sending) return;  // its answer comes first
    show_sending(button);
    if (const std::optional<shared::Error> error = trigger::ui::get_offline_tap_error(home_assistant_.get_status())) {
      show_answer(button.id, std::unexpected(*error));
      return;
    }
    service_.run(button, [this, alive = std::weak_ptr<bool>(alive_), id = button.id](shared::Result<void> result) {
      if (!alive.expired()) show_answer(id, result);
    });
  }

  // The button is being run (by tap, or elsewhere): it shows sending, the latest tap.
  void show_sending(const trigger::TriggerButton& button) {
    std::erase_if(entries_, [&button](const Entry& entry) { return entry.state.id == button.id; });
    entries_.push_back({.state = {.id = button.id, .phase = media::ui::TriggerTap::sending}, .count = ++tap_count_});
    tell();
  }

  // The answer to the button's run: done or failed for a while, then idle. From the main loop: it may come inside
  // run's own call.
  void show_answer(const journal::RecordId& id, shared::Result<void> result) {
    scheduler_.post_job([this, alive = std::weak_ptr<bool>(alive_), id, result] {
      if (alive.expired()) return;
      Entry* entry = find(id);
      if (entry == nullptr || entry->state.phase != media::ui::TriggerTap::sending) return;
      entry->state.phase = result ? media::ui::TriggerTap::done : media::ui::TriggerTap::failed;
      if (!result) entry->state.error = result.error();
      tell();
      const uint32_t shown_ms = result ? trigger::ui::kTapDoneMs : trigger::ui::kTapFailedMs;
      scheduler_.post_delayed_job(shown_ms, [this, alive, id, count = entry->count] {
        if (alive.expired()) return;
        const size_t erased = std::erase_if(entries_, [&id, count](const Entry& shown) {
          return shown.state.id == id && shown.count == count;  // not a newer tap of the same button
        });
        if (erased > 0) tell();
      });
    });
  }

 private:
  struct Entry {
    trigger::ui::TriggerTapState state;
    uint32_t count = 0;  // which tap: a newer one of the same button is not ended by this one's timer
  };

  Entry* find(const journal::RecordId& id) {
    const auto found = std::ranges::find_if(entries_, [&id](const Entry& entry) { return entry.state.id == id; });
    return found == entries_.end() ? nullptr : &*found;
  }
  const Entry* find(const journal::RecordId& id) const {
    const auto found = std::ranges::find_if(entries_, [&id](const Entry& entry) { return entry.state.id == id; });
    return found == entries_.end() ? nullptr : &*found;
  }

  void tell() {
    scheduler_.post_job([this, alive = std::weak_ptr<bool>(alive_)] {
      if (!alive.expired() && on_change_) on_change_();
    });
  }

  trigger::TriggerService& service_;
  const ::home_assistant::HaConnection& home_assistant_;
  shared::Scheduler& scheduler_;
  std::function<void()> on_change_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::vector<Entry> entries_;
  uint32_t tap_count_ = 0;
};

}  // namespace app::ui
