// BootController: see boot_controller.h. LVGL only through the boot screen (boot_screen.h); the order is host-tested.
#include "boot_controller.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "boot_screen.h"
#include "copy/time_text.h"
#include "history/model/home_summary.h"
#include "local_time/model/stockholm_time.h"

namespace app::ui {
namespace {

const char* to_network_word(BootNetwork network) {
  switch (network) {
    case BootNetwork::waiting: return "waiting";
    case BootNetwork::searching: return "searching";
    case BootNetwork::joining: return "joining";
    case BootNetwork::connected: return "connected";
    case BootNetwork::cant_join: return "can't join";
    case BootNetwork::not_set_up: return "not set up";
    case BootNetwork::skipped: return "skipped";
  }
  return "?";
}

const char* to_hue_word(TrainingHue hue) {
  switch (hue) {
    case TrainingHue::clear: return "clear";
    case TrainingHue::clouding: return "clouding";
    case TrainingHue::clouded: return "clouded";
  }
  return "?";
}

}  // namespace

BootController::BootController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {
  // The screen came up before the app: its age says when, in the app's uptime.
  const int64_t now = now_ms();
  state_ = make_boot_state(ports_.start_mode == StartMode::safe, now - get_boot_screen_age_ms());
  facts_.crashes_in_a_row = get_boot_crash_count();
}

BootController::~BootController() { *alive_ = false; }

void BootController::start(bool has_saved_network) {
  // The writer's cached state (journal.h's thread rule), not Journal's.
  const bool is_unreadable = ports_.training.get_status().state == journal::JournalState::unavailable;
  apply(BootTrainingLoaded{.record_count = ports_.record_count, .is_unreadable = is_unreadable});
  apply(BootNetworkStarted{has_saved_network});
  on_link_changed(ports_.network.get_link());
  if (ports_.clock.is_known()) on_clock_known();
}

void BootController::start_safe(std::function<void()> restart) {
  restart_ = std::move(restart);
  show();
}

void BootController::on_link_changed(const network::WifiLink& link) {
  if (link.status == network::WifiStatus::joining || link.status == network::WifiStatus::connected) {
    if (!link.ssid.empty()) facts_.network_name = link.ssid;  // shown, never logged
  }
  if (link.status == network::WifiStatus::joining) apply(BootLinkJoining{});
  if (link.status == network::WifiStatus::connected) apply(BootLinkConnected{});
}

void BootController::on_clock_known() { apply(BootClockKnown{}); }

void BootController::apply(const BootEvent& event) {
  if (has_exited_) return;
  const BootState before = state_;
  state_ = next_boot_state(state_, event, now_ms());
  if (state_.clock == BootClock::set && !state_.is_log_unreadable && !facts_.reading) {
    const history::TrainingState& training = ports_.training.get_state();
    const history::HomeSummary summary = history::make_home_summary(training, ports_.record_time());
    facts_.reading = BootReading{.days_since_last = summary.days_since_last,
                                 .this_week_count = summary.this_week_count,
                                 .weekly_target = summary.weekly_target,
                                 .remind_after_days = training.settings.remind_after_days};
  }
  if (ports_.clock.is_known()) {
    facts_.clock_text =
        copy::to_clock_text(local_time::to_stockholm(ports_.wall_clock.get_unix_s()).minute_of_day);
  }
  log_changes(before);
  show();
  const BootExit exit = get_boot_exit(state_, now_ms());
  if (exit != BootExit::none) {
    has_exited_ = true;
    if (hooks_.log) hooks_.log(exit == BootExit::home ? "boot: home" : "boot: wifi setup");
    // Not inside the network's or the clock's callback: this controller is freed by the exit.
    ports_.scheduler.post_job([alive = std::weak_ptr<bool>(alive_), on_exit = hooks_.on_exit, exit] {
      if (!alive.expired() && on_exit) on_exit(exit);
    });
    return;
  }
  post_deadline();
}

void BootController::log_changes(const BootState& before) {
  if (!hooks_.log) return;
  if (state_.network != before.network) hooks_.log(std::string("boot: network ") + to_network_word(state_.network));
  if (state_.clock != before.clock && state_.clock == BootClock::skipped) hooks_.log("boot: clock skipped");
  if (state_.clock != before.clock && state_.clock == BootClock::set && facts_.reading) {
    const int32_t coefficient =
        get_training_coefficient(facts_.reading->days_since_last, facts_.reading->remind_after_days);
    hooks_.log("boot: coefficient " + std::to_string(coefficient) + " " +
               to_hue_word(get_training_hue(coefficient)));
  }
}

void BootController::show() {
  show_boot_view(make_boot_view(state_, facts_), restart_);
}

// One job at the next deadline (a timeout or the exit); an older one finds nothing to do.
void BootController::post_deadline() {
  const std::optional<int64_t> deadline = get_boot_deadline(state_);
  if (!deadline) return;
  const int64_t wait = std::max<int64_t>(*deadline - now_ms(), 0);
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait), [this, alive = std::weak_ptr<bool>(alive_), at = *deadline] {
    if (alive.expired() || get_boot_deadline(state_) != at) return;
    apply(BootTick{});
  });
}

}  // namespace app::ui
