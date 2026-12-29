#pragma once
// What Settings → SCREEN's rows and the Brightness, Auto-dim and Sleep pages show (ScreenBrightness.dc.html,
// AutoDim.dc.html, Sleep.dc.html), as plain data with every word from the copy table: no LVGL. Built from the
// ScreenService; the app's controller adds the callbacks. The light follow page's: display/ui/light_follow_views.h.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "display/model/display_schedule.h"
#include "display/model/ha_choices.h"
#include "display/service/screen_service.h"

namespace display::ui {

// The pages SCREEN's rows open (the light follow page opens from the Brightness page; Presence sensor's view:
// display/ui/presence_views.h).
enum class ScreenPage { brightness, auto_dim, sleep, presence_sensor };

// The texts a value is shown in.
std::string make_percent_text(int32_t pct);              // "75 %"
std::string make_timeout_text(int32_t timeout_s);        // "30 s", "5 min", "Never" (always on)
std::string make_auto_dim_text(int32_t auto_dim_s);      // "Never", "15 s", "10 min"
std::string make_dim_by_text(int32_t dim_by_pct);        // "50 %", "Lowest"
std::string make_sleep_row_text(const DisplaySchedule& schedule);  // "23:00–07:00", or "Off" without sleep hours
std::string make_rotation_text(int32_t rotation_deg);  // "90°"; an unknown rotation "0°"

// SCREEN's rows (SETTINGS' own list): the values and the steppers' ends, and the section's notice (empty: none).
struct ScreenRows {
  std::string brightness;  // "75 %", or "Follows light" while light follow is on
  std::string auto_dim;
  std::string timeout;
  bool can_shorten_timeout = false;
  bool can_lengthen_timeout = false;
  std::string sleep;
  std::string notice;  // auto-dim's time as long as the screen timeout or longer: it never shows
  std::vector<std::string> rotations;  // Screen rotation's segments, in kScreenRotationsDeg's order: "0°" … "270°"
  int32_t rotation_index = 0;          // the selected one
};
// The brightness, or Follows light while light follow is on (is_following_light).
std::string make_brightness_row_text(const ScreenService& screen);
ScreenRows make_screen_rows(const ScreenService& screen);

// One stepper row of a page.
struct ScreenStepRow {
  std::string label;
  std::string value;
  bool can_less = false;
  bool can_more = false;
  bool is_enabled = true;  // false: drawn dimmed and takes no tap (DIM BY while DIM AFTER is Never)
  std::function<void()> on_less = {};
  std::function<void()> on_more = {};
};

// A line under a page's rows: dim, or in the warning colour.
struct ScreenNote {
  std::string text;
  bool is_warn = false;
};

struct BrightnessView {
  std::string title;  // the header's
  std::string back;
  std::string level_label;  // LEVEL, or SCREEN CEILING while light follow is on (the same setting)
  int32_t level_pct = 100;
  std::string unit;  // "%", after the readout
  int32_t min_pct = 10;
  int32_t max_pct = 100;
  std::string min_text;  // "10", under the slider's ends
  std::string max_text;
  std::function<void(int32_t)> on_slide = {};    // the slider's value while it moves
  std::function<void(int32_t)> on_release = {};  // the value the finger leaves it at
  // The Light follow row, once Home Assistant is logged in (unreachable too): the reference light's name, or Off.
  bool has_light_follow = false;
  std::string light_follow_label;
  std::string light_follow_value;
  std::function<void()> on_light_follow = {};  // opens the light follow page
  std::function<void()> on_back = {};
};
// choices: the light's name (the service keeps only its id).
BrightnessView make_brightness_view(const ScreenService& screen, const HaChoices& choices);
// The readout's number for a slider value: the 5 % step it stands on.
std::string make_level_text(int32_t slider_pct);

struct AutoDimView {
  std::string title;
  std::string back;
  ScreenStepRow after;  // DIM AFTER
  ScreenStepRow by;     // DIM BY
  std::string sleep_hours_only_label;
  bool is_sleep_hours_only = false;
  bool is_sleep_hours_only_enabled = true;
  ScreenNote note;
  std::function<void(bool)> on_sleep_hours_only = {};
  std::function<void()> on_back = {};
};
AutoDimView make_auto_dim_view(const ScreenService& screen);

struct SleepView {
  std::string title;
  std::string back;
  std::string switch_label;  // Sleep schedule
  bool is_on = false;
  std::string off_label;  // OFF FROM
  std::string to_label;   // TO
  int32_t off_minute = 23 * 60;
  int32_t on_minute = 7 * 60;
  ScreenNote note;
  // Stay on while someone is there (`on_if_occupied`): its row shows only with a presence sensor (kept while logged
  // out, as the sensor is).
  bool has_stay_on = false;
  std::string stay_on_label;
  bool is_stay_on = false;
  std::function<void(bool)> on_switch = {};
  std::function<void(bool)> on_stay_on = {};
  std::function<void(int32_t)> on_off_minute = {};
  std::function<void(int32_t)> on_on_minute = {};
  std::function<void()> on_back = {};
};
SleepView make_sleep_view(const ScreenService& screen);

}  // namespace display::ui
