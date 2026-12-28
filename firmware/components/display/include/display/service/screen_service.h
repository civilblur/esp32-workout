// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/service/schedule_service.h at
// 63816ace (the backlight half of ScheduleService); changed: namespace display, the plan 6b name ScreenService; no
// clock, time zone or colour (the clock is local_time's, handed in); the rotation (added 2026-12-28) read when made
// and turned through the set_rotation hook, never at start; the Home Assistant choices handed in
// (set_watched; the app stores them), night from sun.sun, Home Assistant's status read on the tick; new: kept on (the
// session screen), a log port, ScreenControl, the reference max preview, the Presence sensor page's reads.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "display/model/display_schedule.h"
#include "display/model/ha_choices.h"
#include "display/model/presence.h"
#include "display/model/relative_brightness.h"
#include "home_assistant/port/ha_connection.h"
#include "shared/model/setting.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace display {

inline constexpr uint32_t kScheduleTickMs = 1'000;
// A slider's level preview ends this long after the last touch, should its release get lost.
inline constexpr int64_t kPreviewHoldMs = 2'000;
// The watcher name of the screen's entity watches (HaConnection::start_entity_watch).
inline constexpr std::string_view kScreenWatcher = "display";
inline constexpr int64_t kAlertUntilTouch = 0;  // start_alert_wake's length: no end but a touch
// Night for light follow (GLOSSARY "Night"): this entity's state is kNightState; any other, or none, is day.
inline constexpr std::string_view kSunEntityId = "sun.sun";
inline constexpr std::string_view kNightState = "below_horizon";

// What the app's controllers see of the screen (a test double stands in for it in their tests).
class ScreenControl {
 public:
  virtual ~ScreenControl() = default;
  // GLOSSARY "Kept on": while true, the sleep hours, the screen timeout and auto-dim don't apply; a vacant room still
  // turns the screen off.
  virtual void set_kept_on(bool is_kept_on) = 0;
  // GLOSSARY "Alert wake": the brightness, never dimmed, until a touch or length_ms (kAlertUntilTouch: a touch only;
  // a rest's end: Alarm stops after, a banner: kWakeWindowMs). The screen stays lit for at least the wake window.
  virtual void start_alert_wake(int64_t length_ms) = 0;
  virtual bool is_sleep_hours() const = 0;  // the sleep schedule's off hours now
};

// The display slice's public face (spec 6b "The rule, first that applies"): the sleep schedule (`enabled`,
// `off_minute`, `on_minute`, `on_if_occupied`), the screen timeout (`timeout_s`), brightness (`brightness_pct`) and
// auto-dim (`auto_dim_s`, `auto_dim_by_pct`, `dim_sleep_only`), light follow's screen floor (`rel_least`) and
// toggle (`rel_light_off`) and the screen rotation (`rotation_deg`) in NVS namespace `display`; presence and light follow from Home Assistant (set_watched); the
// wake window and the backlight's level (to_backlight_pct). Runs on the main loop only. Home Assistant's status is read
// on each tick and entity callback: connecting or unreachable make presence unknown and keep the light's last level;
// logged out runs as without them (presence unknown, the brightness), the choices kept.
class ScreenService final : public ScreenControl {
 public:
  // set_backlight sets the backlight's level (0 = off; fractions only during a fade); get_touch_idle_ms answers how
  // long since the last touch; is_clock_known and get_local_minute (0..1439, read only while known) say what time it
  // is for the sleep schedule.
  ScreenService(home_assistant::HaConnection& connection, shared::KvStore& store, shared::Clock& clock,
                shared::Scheduler& scheduler,
                std::function<void(float pct)> set_backlight, std::function<int64_t()> get_touch_idle_ms,
                std::function<bool()> is_clock_known, std::function<int32_t()> get_local_minute);

  // Reads the settings, applies the brightness, ticks every kScheduleTickMs. Once; a second call does nothing.
  void start();

  void write_schedule(const DisplaySchedule& schedule);
  const DisplaySchedule& get_schedule() const { return schedule_; }
  bool is_sleep_hours() const override;
  bool is_clock_known() const;  // the sleep schedule waits for it

  // GLOSSARY "Screen rotation": one of kScreenRotationsDeg (any other value counts as 0), read from the store when the
  // service is made. write_rotation_deg stores it and turns the picture at once (set_rotation), also when the save
  // fails (logged: it lasts until a restart).
  void write_rotation_deg(int32_t rotation_deg);
  int32_t get_rotation_deg() const { return rotation_deg_; }
  // Turns the picture (the board's set_display_rotation_deg; the simulator's). Called only by write_rotation_deg: the
  // device turns it before the boot screen from the same setting (display::read_rotation_deg). Empty: none.
  std::function<void(int32_t rotation_deg)> set_rotation;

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

  // The Home Assistant choices (GLOSSARY "Home Assistant choices"; the app reads and stores them, never this
  // service): watches the presence sensor, the reference light and, with a light, sun.sun as kScreenWatcher; one that
  // changed or was cleared is no longer watched, and a new one counts from its first state. The same light again keeps
  // its level; a new reference max applies at once and ends a preview. May come before start.
  void set_watched(const HaChoices& choices);
  // The sensor's state ("on" occupied, "off" vacant); unknown with no sensor, before its first state, for any other
  // state (unavailable, unknown), while Home Assistant is not connected (as last read) and after it connects until the
  // sensor's state comes or the quiet window (home_assistant::kHaQuietMs) ends: the other rules then apply.
  // Turning occupied (not when sent again) is an arrival: the screen wakes (not in the sleep hours). Vacant turns the
  // screen off after the screen timeout (kWakeWindowMs with Never), even while kept on.
  Presence get_presence() const;
  bool has_presence_sensor() const { return !presence_entity_id_.empty(); }  // set_watched's sensor
  // The sensor's last state, while Home Assistant is connected (as last read), was neither "on" nor "off"
  // (unavailable, unknown): not before its first state, not while Home Assistant is away or in the quiet window after
  // it connects (the Presence sensor page tells those apart).
  bool is_presence_unavailable() const;
  // What the Presence sensor page shows changed: the sensor's state, or whether Home Assistant is connected (as the
  // service reads it). Not called by set_watched (the caller redraws).
  std::function<void()> on_presence_changed;

  // Light follow (relative_brightness.h): the reference max from set_watched, the screen floor and the toggle
  // Screen off when the light is off from NVS.
  const RelativeBrightness& get_relative_brightness() const { return relative_; }
  void write_screen_floor_pct(int32_t floor_pct);         // stores it (make_least_pct), ends a preview, applies it
  void write_light_off_screen_off(bool is_screen_off);   // stores it and applies it at once
  // The reference max slider while it moves: the level the light would give with it, as a level preview (ended by
  // set_watched or kPreviewHoldMs after the last touch). The screen floor slider previews its own level
  // (set_level_preview_pct).
  void set_reference_max_preview_pct(int32_t reference_max_pct);
  RelativeNow get_relative_now() const;  // the light follow page's now
  bool has_reference_light() const { return !light_entity_id_.empty(); }  // set_watched's light
  bool is_night() const { return is_night_; }  // sun.sun's last state is kNightState (watched with a light only)
  home_assistant::HaStatus get_ha_status() const { return connection_.get_status(); }  // now, not the tick's
  std::function<void()> on_relative_light_changed;  // the light's level, or whether it is available, changed

  void set_kept_on(bool is_kept_on) override;
  bool is_kept_on() const { return is_kept_on_; }
  void start_wake();  // a touch on the dark screen: backlight on until uptime + kWakeWindowMs
  void start_alert_wake(int64_t length_ms) override;
  bool is_backlight_on() const;
  bool is_backlight_dimmed() const;  // on, at the auto-dimmed level or fading to it: a touch undims and still acts
  int32_t get_backlight_pct() const { return backlight_pct_; }  // the level it is at, or fading to

  // Recompute; a new level calls set_backlight and on_backlight_changed. Auto-dim setting in on a lit screen starts
  // the dim fade (kDimFadeMs) instead, a level the light gave the follow fade (kFollowFadeMs); any other new level
  // ends a fade and applies at once.
  void refresh_backlight();
  std::function<void(bool is_on)> on_backlight_changed;  // each new level: off, dimmed (as the fade starts), undimmed
  std::function<void(std::string_view line)> log;        // the slice's log lines; empty: none

 private:
  // The dim fade or the follow fade while it runs: from the level shown as it started to backlight_pct_.
  struct Fade {
    float from_pct;
    int64_t started_ms;  // uptime
    int64_t length_ms;
    bool is_dim;  // the dim fade; else the follow fade
  };
  void start_fade(int64_t length_ms, bool is_dim);
  void refresh_fade();  // the fade's level now, then again every step until it is over or cut short
  void set_shown_pct(float level_pct);
  void refresh_backlight_level(bool is_light_change);  // is_light_change: the light, night or their settings changed
  int32_t get_undimmed_pct() const;  // the brightness, or what the light makes of it
  int32_t get_relative_pct(const RelativeBrightness& relative) const;
  bool is_light_off_at_night() const;
  bool is_kept_off_by_light() const;
  std::optional<uint16_t> get_local_minute() const;
  void post_tick_job();
  // Home Assistant's status now (apply_ha_status when it changed), then the quiet window's end once it is over.
  void refresh_ha_status();
  // Logged out drops the last states (fresh ones after the next login); connected starts the quiet window; a change of
  // whether the light is available calls on_relative_light_changed.
  void apply_ha_status(home_assistant::HaStatus status);
  void end_quiet_window();
  void start_watch(std::string_view entity_id);
  void apply_entity_state(const home_assistant::EntityState& entity);
  void apply_presence_state(const home_assistant::EntityState& entity);
  void apply_light_state(const home_assistant::EntityState& entity);
  void apply_sun_state(const home_assistant::EntityState& entity);
  // refresh_backlight_level (once started), the timeout counted from now when presence was lost on a lit screen.
  void refresh_presence_backlight(Presence previous, bool is_light_change = false);
  void write_log(std::string_view line) const;

  home_assistant::HaConnection& connection_;
  shared::SettingsStore settings_;
  shared::Clock& clock_;
  shared::Scheduler& scheduler_;
  std::function<void(float)> set_backlight_;
  std::function<int64_t()> get_touch_idle_ms_;
  std::function<bool()> is_clock_known_;
  std::function<int32_t()> get_local_minute_;
  int32_t rotation_deg_ = 0;
  DisplaySchedule schedule_;
  int32_t timeout_s_ = 0;
  int32_t brightness_pct_ = 100;
  int32_t auto_dim_s_ = 0;
  int32_t dim_by_pct_ = 0;
  bool is_dim_in_sleep_hours_only_ = false;
  bool is_started_ = false;
  bool is_kept_on_ = false;
  // The last refresh's "due on" (false before the first: a start inside the sleep hours is dark at once); a lit screen
  // that stops being due on keeps the last touch's wake window.
  bool was_due_on_ = false;
  int64_t wake_until_ms_ = 0;
  // The watched entities (set_watched); empty = none. sun.sun is watched while light_entity_id_ is set.
  std::string presence_entity_id_;
  std::string light_entity_id_;
  home_assistant::HaStatus ha_status_ = home_assistant::HaStatus::logged_out;  // as last read
  // Uptime the quiet window after Home Assistant connected ends; presence is unknown until then or until the sensor's
  // state comes. nullopt: none running.
  std::optional<int64_t> quiet_until_ms_;
  // The sensor's last state (unknown: none yet, or no value); get_presence reads it only while connected.
  Presence sensor_presence_ = Presence::unknown;
  bool is_presence_reported_ = false;  // the sensor sent a state (any) since it was set or since the last login
  std::optional<int64_t> arrived_ms_;  // uptime when the sensor last turned occupied: counts as a touch (not for dim)
  std::optional<int64_t> woken_ms_;    // uptime of the last start_wake (a tap on the dark screen, an alert): undims
  int64_t vacant_since_ms_ = 0;        // uptime when presence last turned vacant (0: long ago)
  // Uptime when presence became unknown while the screen was on: the screen timeout counts from then at the latest
  // (never dark at once); nullopt = from the last touch.
  std::optional<int64_t> unknown_since_ms_;
  // Uptime when presence became unknown from vacant on a dark screen: it stays dark (not lit by Never or kept on) until
  // a touch, an arrival (the reference light turned on) or presence is known again; the wake window (an alert) still
  // lights it.
  std::optional<int64_t> dark_held_since_ms_;
  int32_t backlight_pct_ = 100;  // the board starts with the backlight at full; a fade's end while it runs
  int32_t undimmed_pct_ = 100;   // backlight_pct_ without auto-dim
  float shown_pct_ = 100;        // what the board was last given: a fade starts from it
  std::optional<Fade> fade_;
  bool is_fade_job_posted_ = false;  // one chain of steps, also when a fade replaces another
  std::optional<int32_t> level_preview_pct_;
  std::optional<int64_t> alert_woken_ms_;  // uptime of the last start_alert_wake
  int64_t alert_length_ms_ = kWakeWindowMs;  // its length_ms (kAlertUntilTouch: until a touch)
  RelativeBrightness relative_;
  std::optional<LightReading> light_;  // the light's last real level; nullopt until it reports
  bool is_light_reported_ = false;     // its last state was a real one (not unavailable or unknown)
  bool is_night_ = false;              // sun.sun's last state is kNightState
};

}  // namespace display
