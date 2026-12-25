#include "app/model/boot_sequence.h"

#include <algorithm>
#include <variant>

namespace app {
namespace {

template <class... Fs>
struct Overloaded : Fs... {
  using Fs::operator()...;
};
template <class... Fs>
Overloaded(Fs...) -> Overloaded<Fs...>;

// The NETWORK line is final: the CLOCK line comes, with the time when it is known.
void open_clock(BootState& state, int64_t now_ms, bool is_network_failed) {
  state.clock = state.is_clock_known ? BootClock::set : is_network_failed ? BootClock::skipped : BootClock::pending;
  state.clock_since_ms = now_ms;
}

void apply_timeouts(BootState& state, int64_t now_ms) {
  const bool is_search_over =
      state.network == BootNetwork::searching && now_ms - state.network_since_ms >= kBootSearchMs;
  const bool is_join_over = state.network == BootNetwork::joining && now_ms - state.network_since_ms >= kBootJoinMs;
  if (is_search_over || is_join_over) {
    state.network = BootNetwork::cant_join;
    state.network_since_ms = now_ms;
    open_clock(state, now_ms, true);
  }
  if (state.clock == BootClock::pending && now_ms - state.clock_since_ms >= kBootClockMs) {
    state.clock = BootClock::skipped;
    state.clock_since_ms = now_ms;
  }
}

// When the screen leaves, and for where; none while it waits for an event.
struct ExitPlan {
  int64_t at_ms;
  BootExit exit;
};
std::optional<ExitPlan> get_exit_plan(const BootState& state) {
  if (state.is_safe_start) return std::nullopt;
  const int64_t earliest = state.shown_ms + kBootMinShownMs;
  if (state.network == BootNetwork::not_set_up) {
    return ExitPlan{std::max(earliest, state.network_since_ms + kBootCantJoinMs), BootExit::setup};
  }
  // An unreadable log has no reading to resolve: it leaves as with CLOCK SKIPPED.
  if (state.clock == BootClock::set && !state.is_log_unreadable) {
    return ExitPlan{std::max(earliest, state.clock_since_ms + kBootResolveMs + kBootHoldMs), BootExit::home};
  }
  if (state.clock == BootClock::set || state.clock == BootClock::skipped) {
    const int64_t held = state.network == BootNetwork::cant_join ? kBootCantJoinMs : 0;
    return ExitPlan{std::max(earliest, state.clock_since_ms + held), BootExit::home};
  }
  return std::nullopt;
}

}  // namespace

int32_t get_training_coefficient(std::optional<int32_t> days_since_last, int32_t remind_after_days) {
  if (!days_since_last || remind_after_days <= 0 || *days_since_last <= 0) return 0;
  const int64_t days = *days_since_last;
  const int64_t remind = remind_after_days;
  const int64_t rounded = (days * 200 + remind) / (remind * 2);  // days × 100 / remind, half up
  return static_cast<int32_t>(std::min<int64_t>(rounded, kTrainingCoefficientCap));
}

TrainingHue get_training_hue(int32_t coefficient) {
  if (coefficient >= 200) return TrainingHue::clouded;
  if (coefficient >= 100) return TrainingHue::clouding;
  return TrainingHue::clear;
}

BootState make_boot_state(bool is_safe_start, int64_t now_ms) {
  BootState state;
  state.is_safe_start = is_safe_start;
  state.shown_ms = now_ms;
  if (is_safe_start) {
    state.network = BootNetwork::skipped;
    state.clock = BootClock::skipped;
    state.network_since_ms = now_ms;
    state.clock_since_ms = now_ms;
  }
  return state;
}

BootState next_boot_state(BootState state, const BootEvent& event, int64_t now_ms) {
  if (state.is_safe_start) return state;
  apply_timeouts(state, now_ms);
  std::visit(Overloaded{[&](const BootTrainingLoaded& loaded) {
                          state.record_count = loaded.record_count;
                          state.is_log_unreadable = loaded.is_unreadable;
                        },
                        [&](const BootNetworkStarted& started) {
                          if (state.network != BootNetwork::waiting) return;
                          state.network = started.has_saved_network ? BootNetwork::searching : BootNetwork::not_set_up;
                          state.network_since_ms = now_ms;
                        },
                        [&](const BootLinkJoining&) {
                          if (state.network != BootNetwork::searching) return;
                          state.network = BootNetwork::joining;
                          state.network_since_ms = now_ms;
                        },
                        [&](const BootLinkConnected&) {
                          if (state.network != BootNetwork::searching && state.network != BootNetwork::joining) return;
                          state.network = BootNetwork::connected;
                          state.network_since_ms = now_ms;
                          open_clock(state, now_ms, false);
                        },
                        [&](const BootClockKnown&) {
                          state.is_clock_known = true;
                          if (state.clock != BootClock::pending) return;
                          state.clock = BootClock::set;
                          state.clock_since_ms = now_ms;
                        },
                        [&](const BootTick&) {}},
             event);
  return state;
}

BootExit get_boot_exit(const BootState& state, int64_t now_ms) {
  const std::optional<ExitPlan> plan = get_exit_plan(state);
  if (!plan || now_ms < plan->at_ms) return BootExit::none;
  return plan->exit;
}

std::optional<int64_t> get_boot_deadline(const BootState& state) {
  if (const std::optional<ExitPlan> plan = get_exit_plan(state)) return plan->at_ms;
  switch (state.network) {
    case BootNetwork::searching: return state.network_since_ms + kBootSearchMs;
    case BootNetwork::joining: return state.network_since_ms + kBootJoinMs;
    default: break;
  }
  if (state.clock == BootClock::pending) return state.clock_since_ms + kBootClockMs;
  return std::nullopt;
}

bool is_boot_scanning(const BootState& state) {
  if (state.is_safe_start) return false;
  return state.clock != BootClock::set && state.clock != BootClock::skipped;
}

}  // namespace app
