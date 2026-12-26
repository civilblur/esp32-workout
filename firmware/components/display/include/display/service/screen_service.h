// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/service/schedule_service.h at
// 63816ace (the backlight half of ScheduleService); changed: namespace display, the plan 6b name ScreenService; no
// clock, time zone, rotation or colour (the clock is local_time's, handed in); no Home Assistant yet: presence comes
// in through apply_presence_state (plan 6b's entity watch calls it), and light follow, sun.sun and the follow fade are
// plan 6b's; new: kept on (the session screen), a log port, ScreenControl.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include "display/model/display_schedule.h"
#include "display/model/presence.h"
#include "shared/model/setting.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace display {

inline constexpr uint32_t kScheduleTickMs = 1'000;
// A slider's level preview ends this long after the last touch, should its release get lost.
inline constexpr int64_t kPreviewHoldMs = 2'000;

// What the app's controllers see of the screen (a test double stands in for it in their tests).
class ScreenControl {
 public:
  virtual ~ScreenControl() = default;
  // GLOSSARY "Kept on": while true, the sleep hours, the screen timeout and auto-dim don't apply.
  virtual void set_kept_on(bool is_kept_on) = 0;
  // GLOSSARY "Alert wake": the brightness, never dimmed, until a touch or kWakeWindowMs.
  virtual void start_alert_wake() = 0;
  virtual bool is_sleep_hours() const = 0;  // the sleep schedule's off hours now
};

// The display slice's public face (spec 6b "The rule, first that applies"): the sleep schedule (`enabled`,
// `off_minute`, `on_minute`, `on_if_occupied`), the screen timeout (`timeout_s`), brightness (`brightness_pct`) and
// auto-dim (`auto_dim_s`, `auto_dim_by_pct`, `dim_sleep_only`) in NVS namespace `display`; presence; the wake window
// and the backlight's level (to_backlight_pct). Runs on the main loop only.
class ScreenService final : public ScreenControl {
 public:
  // set_backlight sets the backlight's level (0 = off; fractions only during a fade); get_touch_idle_ms answers how
  // long since the last touch; is_clock_known and get_local_minute (0..1439, read only while known) say what time it
  // is for the sleep schedule.
  ScreenService(shared::KvStore& store, shared::Clock& clock, shared::Scheduler& scheduler,
                std::function<void(float pct)> set_backlight, std::function<int64_t()> get_touch_idle_ms,
                std::function<bool()> is_clock_known, std::function<int32_t()> get_local_minute);

  // Reads the settings, applies the brightness, ticks every kScheduleTickMs. Once; a second call does nothing.
  void start();

  void write_schedule(const DisplaySchedule& schedule);
  const DisplaySchedule& get_schedule() const { return schedule_; }
  bool is_sleep_hours() const override;
  bool is_clock_known() const;  // the sleep schedule waits for it

  void write_timeout_s(int32_t timeout_s);  // one of kScreenTimeoutOptions; 0 = always on
  int32_t get_timeout_s() const { return timeout_s_; }

  void set_brightness_pct(int32_t brightness_pct);    // applies at once without storing (the slider while it moves)
  void write_brightness_pct(int32_t brightness_pct);  // stores it and applies it at once
  int32_t get_brightness_pct() const { return brightness_pct_; }
  // A level shown as it is while a slider moves (GLOSSARY "Level preview"); ended by the write_… that follows it, or
  // kPreviewHoldMs after the last touch.
  void set_level_preview_pct(int32_t level_pct);

  void write_auto_dim_s(int32_t auto_dim_s);  // one of kAutoDimOptions; 0 = never
  int32_t get_auto_dim_s() const { return auto_dim_s_; }
  void write_dim_by_pct(int32_t dim_by_pct);  // one of kAutoDimLevelOptions; 0 = the lowest
  int32_t get_dim_by_pct() const { return dim_by_pct_; }
  void write_dim_in_sleep_hours_only(bool is_only);  // SLEEP HOURS ONLY
  bool is_dim_in_sleep_hours_only() const { return is_dim_in_sleep_hours_only_; }

  // Presence (plan 6b plugs the sensor in): whether a sensor is chosen (none: unknown, and the plain touch timeout),
  // and each new state it reports ("on", "off"; anything else keeps the last real state). Turning occupied is an
  // arrival: the screen wakes (not in the sleep hours, unless STAY ON WHILE SOMEONE IS THERE).
  void set_has_presence_sensor(bool has_sensor);
  void apply_presence_state(std::string_view state);
  Presence get_presence() const;

  void set_kept_on(bool is_kept_on) override;
  bool is_kept_on() const { return is_kept_on_; }
  void start_wake();  // a touch on the dark screen: backlight on until uptime + kWakeWindowMs
  void start_alert_wake() override;
  bool is_backlight_on() const;
  bool is_backlight_dimmed() const;  // on, at the auto-dimmed level or fading to it: a touch undims and still acts
  int32_t get_backlight_pct() const { return backlight_pct_; }  // the level it is at, or fading to

  // Recompute; a new level calls set_backlight and on_backlight_changed. Auto-dim setting in on a lit screen starts
  // the dim fade (kDimFadeMs) instead; any other new level ends a fade and applies at once.
  void refresh_backlight();
  std::function<void(bool is_on)> on_backlight_changed;  // each new level: off, dimmed (as the fade starts), undimmed
  std::function<void(std::string_view line)> log;        // the slice's log lines; empty: none

 private:
  // The dim fade while it runs: from the level shown as it started to backlight_pct_.
  struct Fade {
    float from_pct;
    int64_t started_ms;  // uptime
    int64_t length_ms;
    bool is_dim;  // the dim fade (plan 6b adds the follow fade)
  };
  void start_fade(int64_t length_ms, bool is_dim);
  void refresh_fade();  // the fade's level now, then again every step until it is over or cut short
  void set_shown_pct(float level_pct);
  int32_t get_undimmed_pct() const;  // the brightness (plan 6b: what the light makes of it)
  std::optional<uint16_t> get_local_minute() const;
  void post_tick_job();
  void refresh_presence_backlight(Presence previous);
  void write_log(std::string_view line) const;

  shared::SettingsStore settings_;
  shared::Clock& clock_;
  shared::Scheduler& scheduler_;
  std::function<void(float)> set_backlight_;
  std::function<int64_t()> get_touch_idle_ms_;
  std::function<bool()> is_clock_known_;
  std::function<int32_t()> get_local_minute_;
  DisplaySchedule schedule_;
  int32_t timeout_s_ = 0;
  int32_t brightness_pct_ = 100;
  int32_t auto_dim_s_ = 0;
  int32_t dim_by_pct_ = 0;
  bool is_dim_in_sleep_hours_only_ = false;
  bool is_started_ = false;
  bool is_kept_on_ = false;
  // The last refresh's sleep hours (none before the first: a start inside them is dark at once); their beginning keeps
  // the last touch's wake window.
  std::optional<bool> was_sleep_hours_;
  int64_t wake_until_ms_ = 0;
  bool has_presence_sensor_ = false;
  Presence sensor_presence_ = Presence::unknown;  // the sensor's last real state; unknown until it reports
  std::optional<int64_t> arrived_ms_;  // uptime when the sensor last turned occupied: counts as a touch (not for dim)
  std::optional<int64_t> woken_ms_;    // uptime of the last start_wake (a tap on the dark screen, an alert): undims
  int64_t vacant_since_ms_ = 0;        // uptime when the sensor last turned vacant
  // Uptime when presence became unknown while the screen was on: the screen timeout counts from then at the latest
  // (never dark at once); nullopt = from the last touch.
  std::optional<int64_t> unknown_since_ms_;
  int32_t backlight_pct_ = 100;  // the board starts with the backlight at full; a fade's end while it runs
  int32_t undimmed_pct_ = 100;   // backlight_pct_ without auto-dim
  float shown_pct_ = 100;        // what the board was last given: a fade starts from it
  std::optional<Fade> fade_;
  bool is_fade_job_posted_ = false;  // one chain of steps, also when a fade replaces another
  std::optional<int32_t> level_preview_pct_;
  std::optional<int64_t> alert_woken_ms_;  // uptime of the last start_alert_wake
};

}  // namespace display
