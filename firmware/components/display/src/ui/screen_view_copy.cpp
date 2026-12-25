// The views of Settings → SCREEN and its pages: see display/ui/screen_views.h.
#include <array>
#include <string_view>

#include "copy/copy.h"
#include "copy/time_text.h"
#include "display/model/display_brightness.h"
#include "display/model/screen_timeout.h"
#include "display/ui/screen_views.h"

namespace display::ui {
namespace {

using copy::CopyId;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

// Seconds as the steppers say them: under a minute "30 s", then whole minutes ("60 s" stays, as on
// esp32-music-display's lists: 60 s, then 5 min).
std::string make_seconds_text(int32_t seconds) {
  if (seconds <= 60) return format_text(CopyId::unit_seconds, std::to_string(seconds));
  return format_text(CopyId::unit_minutes, std::to_string(seconds / 60));
}

// Auto-dim's time as long as the screen timeout or longer: the screen is off before it would dim.
bool is_off_before_dim(const ScreenService& screen) {
  return screen.get_auto_dim_s() > 0 && screen.get_timeout_s() > 0 && screen.get_auto_dim_s() >= screen.get_timeout_s();
}

}  // namespace

std::string make_percent_text(int32_t pct) { return format_text(CopyId::percent, std::to_string(pct)); }

std::string make_timeout_text(int32_t timeout_s) {
  const int32_t known_s = make_timeout_s(timeout_s);
  return known_s == 0 ? get_text(CopyId::never) : make_seconds_text(known_s);  // Screen off after: Never
}

std::string make_auto_dim_text(int32_t auto_dim_s) {
  const int32_t known_s = make_auto_dim_s(auto_dim_s);
  return known_s == 0 ? get_text(CopyId::never) : make_seconds_text(known_s);
}

std::string make_dim_by_text(int32_t dim_by_pct) {
  const int32_t known_pct = make_dim_by_pct(dim_by_pct);
  return known_pct == 0 ? get_text(CopyId::dim_lowest) : make_percent_text(known_pct);
}

std::string make_sleep_row_text(const DisplaySchedule& schedule) {
  if (!has_sleep_hours(schedule)) return get_text(CopyId::off);
  const std::string off = copy::to_clock_text(schedule.off_minute);
  const std::string on = copy::to_clock_text(schedule.on_minute);
  const std::array<std::string_view, 2> values{off, on};
  return copy::format_copy(CopyId::sleep_range, copy::Language::en, values);
}

std::string make_brightness_row_text(const ScreenService& screen) {
  return make_percent_text(screen.get_brightness_pct());
}

ScreenRows make_screen_rows(const ScreenService& screen) {
  const int32_t timeout_s = screen.get_timeout_s();
  return {.brightness = make_brightness_row_text(screen),
          .auto_dim = make_auto_dim_text(screen.get_auto_dim_s()),
          .timeout = make_timeout_text(timeout_s),
          .can_shorten_timeout = can_step_timeout(timeout_s, -1),
          .can_lengthen_timeout = can_step_timeout(timeout_s, 1),
          .sleep = make_sleep_row_text(screen.get_schedule()),
          .notice = is_off_before_dim(screen) ? get_text(CopyId::auto_dim_off_first) : std::string()};
}

std::string make_level_text(int32_t slider_pct) { return std::to_string(to_brightness_step_pct(slider_pct)); }

BrightnessView make_brightness_view(const ScreenService& screen) {
  return {.title = get_text(CopyId::brightness),
          .back = get_text(CopyId::back),
          .level_label = get_text(CopyId::brightness_level),
          .level_pct = screen.get_brightness_pct(),
          .unit = get_text(CopyId::unit_percent),
          .min_pct = kDisplayBrightnessMinPct,
          .max_pct = kDisplayBrightnessMaxPct,
          .min_text = std::to_string(kDisplayBrightnessMinPct),
          .max_text = std::to_string(kDisplayBrightnessMaxPct)};
}

AutoDimView make_auto_dim_view(const ScreenService& screen) {
  const int32_t after_s = screen.get_auto_dim_s();
  const int32_t by_pct = screen.get_dim_by_pct();
  const bool is_never = after_s == 0;
  AutoDimView view{.title = get_text(CopyId::auto_dim),
                   .back = get_text(CopyId::back),
                   .after = {.label = get_text(CopyId::dim_after),
                             .value = make_auto_dim_text(after_s),
                             .can_less = step_auto_dim_s(after_s, -1) != after_s,
                             .can_more = step_auto_dim_s(after_s, 1) != after_s},
                   .by = {.label = get_text(CopyId::dim_by),
                          .value = make_dim_by_text(by_pct),
                          .can_less = step_dim_by_pct(by_pct, -1) != by_pct,
                          .can_more = step_dim_by_pct(by_pct, 1) != by_pct,
                          .is_enabled = !is_never},
                   .sleep_hours_only_label = get_text(CopyId::sleep_hours_only),
                   .is_sleep_hours_only = screen.is_dim_in_sleep_hours_only(),
                   .is_sleep_hours_only_enabled = !is_never};
  if (is_never) {
    view.note = {get_text(CopyId::auto_dim_never_note), false};
  } else if (is_off_before_dim(screen)) {
    view.note = {get_text(CopyId::auto_dim_off_first), true};
  } else if (screen.is_dim_in_sleep_hours_only() && !has_sleep_hours(screen.get_schedule())) {
    view.note = {get_text(CopyId::auto_dim_sleep_off), true};
  } else {
    const int32_t dimmed_pct = to_dimmed_pct(screen.get_brightness_pct(), by_pct);
    view.note = {format_text(CopyId::auto_dim_fades_to, std::to_string(dimmed_pct)), false};
  }
  return view;
}

SleepView make_sleep_view(const ScreenService& screen) {
  const DisplaySchedule& schedule = screen.get_schedule();
  SleepView view{.title = get_text(CopyId::sleep),
                 .back = get_text(CopyId::back),
                 .switch_label = get_text(CopyId::sleep_schedule),
                 .is_on = schedule.is_enabled,
                 .off_label = get_text(CopyId::sleep_off_from),
                 .to_label = get_text(CopyId::sleep_to),
                 .off_minute = schedule.off_minute,
                 .on_minute = schedule.on_minute};
  if (!schedule.is_enabled) return view;
  if (!screen.is_clock_known()) {
    view.note = {get_text(CopyId::sleep_waits_for_clock), true};
  } else if (schedule.off_minute == schedule.on_minute) {
    view.note = {get_text(CopyId::sleep_same_times), true};
  } else {
    view.note = {get_text(CopyId::sleep_tap_note), false};
  }
  return view;
}

}  // namespace display::ui
