// make_boot_view: see app/ui/boot_view_copy.h.
#include "app/ui/boot_view_copy.h"

#include <string_view>
#include <utility>

#include "copy/copy.h"
#include "ui_kit/text_case.h"

namespace app::ui {
namespace {

using copy::CopyId;
using ui_kit::BootLine;
using ui_kit::BootLook;
using ui_kit::BootReadout;
using ui_kit::BootTone;
using ui_kit::BootView;

constexpr std::string_view kUnknown = "--";
constexpr std::string_view kClockUnknown = "--:--";

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

BootLine make_line(CopyId name, CopyId status, BootLook look) { return {get_word(name), get_word(status), look}; }

void add_network_lines(const BootState& state, const BootFacts& facts, std::vector<BootLine>& lines) {
  switch (state.network) {
    case BootNetwork::waiting: return;
    case BootNetwork::searching: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_searching, BootLook::pending)); return;
    case BootNetwork::joining: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_joining, BootLook::pending)); break;
    case BootNetwork::connected: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_connected, BootLook::done)); break;
    case BootNetwork::cant_join: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_cant_join, BootLook::warn)); break;
    case BootNetwork::not_set_up: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_not_set_up, BootLook::warn)); return;
    case BootNetwork::skipped: lines.push_back(make_line(CopyId::boot_network, CopyId::boot_skipped, BootLook::skipped)); return;
  }
  // The network's name as given, on its own row in the body role: never in a line's (upper-cased) label role.
  if (!facts.network_name.empty()) lines.push_back({"", facts.network_name, BootLook::done});
}

void add_clock_line(const BootState& state, const BootFacts& facts, std::vector<BootLine>& lines) {
  switch (state.clock) {
    case BootClock::waiting: return;
    case BootClock::pending: lines.push_back({get_word(CopyId::boot_clock), "", BootLook::pending}); return;
    case BootClock::set: lines.push_back({get_word(CopyId::boot_clock), facts.clock_text, BootLook::done}); return;
    case BootClock::skipped: lines.push_back(make_line(CopyId::boot_clock, CopyId::boot_skipped, BootLook::skipped)); return;
  }
}

std::vector<BootLine> make_lines(const BootState& state, const BootFacts& facts) {
  std::vector<BootLine> lines{make_line(CopyId::boot_display, CopyId::boot_ok, BootLook::done),
                              make_line(CopyId::boot_touch, CopyId::boot_ok, BootLook::done)};
  if (state.is_safe_start) {
    lines.push_back(make_line(CopyId::boot_training_log, CopyId::boot_skipped, BootLook::skipped));
  } else if (state.is_log_unreadable) {
    // The words don't fit beside TRAINING LOG: a row of their own, as the network's name.
    lines.push_back({get_word(CopyId::boot_training_log), "", BootLook::warn});
    lines.push_back({"", get_word(CopyId::boot_cant_read), BootLook::warn});
  } else if (state.record_count) {
    lines.push_back({get_word(CopyId::boot_training_log), std::to_string(*state.record_count), BootLook::done});
  } else {
    lines.push_back({get_word(CopyId::boot_training_log), "", BootLook::pending});
  }
  add_network_lines(state, facts, lines);
  add_clock_line(state, facts, lines);
  return lines;
}

std::vector<BootReadout> make_readouts(const std::optional<BootReading>& reading) {
  BootReadout last;
  last.label = get_word(CopyId::last_session);
  last.value = std::string(kUnknown);
  BootReadout week;
  week.label = get_word(CopyId::this_week);
  week.value = std::string(kUnknown);
  if (reading) {
    last.is_known = true;
    week.is_known = true;
    if (!reading->days_since_last) {
      last.value = ui_kit::to_upper_latin1(get_word(CopyId::none_yet));
    } else if (*reading->days_since_last <= 0) {
      last.value = ui_kit::to_upper_latin1(get_word(CopyId::today));
    } else {
      last.value = std::to_string(*reading->days_since_last);
      last.unit = get_word(*reading->days_since_last == 1 ? CopyId::unit_day_ago : CopyId::unit_days_ago);
    }
    week.value = std::to_string(reading->this_week_count);
    week.unit = "/ " + std::to_string(reading->weekly_target);
  }
  return {std::move(last), std::move(week)};
}

void add_safe_start(const BootFacts& facts, BootView& view) {
  view.tone = BootTone::safe;
  view.ring_tag = get_word(CopyId::boot_restarts_tag);
  view.ring_label = get_word(CopyId::boot_restarts);
  view.hero = std::to_string(facts.crashes_in_a_row);
  view.is_lit = true;
  view.hue = get_word(CopyId::boot_in_a_row);
  view.note = get_word(CopyId::safe_start_detail);
  view.safe_title = get_word(CopyId::boot_safe_start);
  view.safe_detail = get_word(CopyId::boot_safe_detail);
  view.retry = get_word(CopyId::safe_start_retry);
}

// The reticle's number, the hue and the verdict: scanning until the clock is set, then the coefficient's reading.
void add_reading(const BootState& state, const BootFacts& facts, BootView& view) {
  view.ring_tag = get_word(CopyId::boot_coefficient_tag);
  view.ring_label = get_word(CopyId::boot_coefficient);
  view.hue_tag = get_word(CopyId::boot_hue_tag);
  const bool has_reading = state.clock == BootClock::set && !state.is_log_unreadable;
  view.readouts = make_readouts(has_reading ? facts.reading : std::nullopt);
  if (state.clock == BootClock::skipped || state.is_log_unreadable) {
    // No clock or no log, no verdict (the mockup): no hue word, no SCANNING; after CAN'T JOIN the reason alone.
    view.hero = std::string(kUnknown);
    view.hue_tag.clear();
    if (state.network == BootNetwork::cant_join) view.detail = get_word(CopyId::wifi_cant_join_unnamed);
    if (state.network == BootNetwork::not_set_up) view.detail = get_word(CopyId::wifi_choose);  // the pages follow
    return;
  }
  if (state.clock != BootClock::set || !facts.reading) {
    view.hero = std::string(kUnknown);
    view.hue = get_word(CopyId::boot_scanning);
    view.verdict_tag = get_word(CopyId::boot_scan_tag);
    view.verdict_label = get_word(CopyId::boot_scan);
    view.verdict = get_word(CopyId::boot_scanning);
    view.detail = get_word(state.network == BootNetwork::cant_join    ? CopyId::wifi_cant_join_unnamed
                           : state.network == BootNetwork::not_set_up ? CopyId::wifi_choose
                                                                      : CopyId::boot_waiting_network);
    return;
  }
  const BootReading& reading = *facts.reading;
  const int32_t coefficient = get_training_coefficient(reading.days_since_last, reading.remind_after_days);
  const TrainingHue hue = get_training_hue(coefficient);
  view.hero = std::to_string(coefficient);
  view.is_lit = true;
  if (hue == TrainingHue::clear) {
    view.hue = get_word(CopyId::boot_clear);
    view.verdict_tag = get_word(CopyId::boot_verdict_tag);
    view.verdict_label = get_word(CopyId::boot_verdict);
    view.verdict = get_word(CopyId::boot_not_a_target);
    view.detail = get_word(CopyId::boot_trigger_locked);
    view.is_detail_label = true;
    return;
  }
  view.tone = BootTone::clouded;
  view.hue = get_word(hue == TrainingHue::clouding ? CopyId::boot_clouding : CopyId::boot_clouded);
  view.verdict_tag = get_word(CopyId::boot_enforcement_tag);
  view.verdict_label = get_word(CopyId::boot_enforcement);
  view.verdict = get_word(CopyId::boot_training);
  const int32_t day_count = reading.days_since_last.value_or(0);
  const std::string days = std::to_string(day_count);
  const std::string_view values[] = {days};
  view.detail = day_count == 1 ? get_word(CopyId::reminder_days_one)
                               : copy::format_copy(CopyId::reminder_days, copy::Language::en, values);
}

}  // namespace

BootView make_boot_view(const BootState& state, const BootFacts& facts) {
  BootView view;
  view.is_scanning = is_boot_scanning(state);
  view.is_clock_known = !state.is_safe_start && !facts.clock_text.empty();
  view.clock = view.is_clock_known ? facts.clock_text : std::string(kClockUnknown);
  view.lines = make_lines(state, facts);
  if (state.is_safe_start) {
    add_safe_start(facts, view);
  } else {
    add_reading(state, facts, view);
  }
  return view;
}

}  // namespace app::ui
