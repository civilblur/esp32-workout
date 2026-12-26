// Copied from esp32-music-display components/screen_schedule/src/service/schedule_service.cpp at 63816ace (the
// backlight half: refresh_backlight_level, the dim fade, the wake window, the alert wake, presence and the slider's
// preview); changed: no Home Assistant connection, clock, time zone, rotation or light follow (plan 6b brings the
// light back into get_undimmed_pct and the follow fade), the log through a port; new: kept on (the session screen),
// no auto-dim during an alert wake, and the wake window for whoever just left a kept-on screen.
#include "display/service/screen_service.h"

#include <algorithm>
#include <string>
#include <utility>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "display/model/screen_timeout.h"

namespace display {
namespace {

uint16_t read_minute(const shared::SettingsStore& settings, const shared::Setting<int32_t>& setting) {
  const int32_t minute = settings.read_setting(setting);
  return static_cast<uint16_t>(minute >= 0 && minute < kMinutesPerDay ? minute : setting.default_value);
}

}  // namespace

ScreenService::ScreenService(shared::KvStore& store, shared::Clock& clock, shared::Scheduler& scheduler,
                             std::function<void(float)> set_backlight, std::function<int64_t()> get_touch_idle_ms,
                             std::function<bool()> is_clock_known, std::function<int32_t()> get_local_minute)
    : settings_(store),
      clock_(clock),
      scheduler_(scheduler),
      set_backlight_(std::move(set_backlight)),
      get_touch_idle_ms_(std::move(get_touch_idle_ms)),
      is_clock_known_(std::move(is_clock_known)),
      get_local_minute_(std::move(get_local_minute)) {}

void ScreenService::start() {
  if (is_started_) return;  // one tick chain
  is_started_ = true;
  schedule_ = DisplaySchedule{settings_.read_setting(kScheduleEnabledSetting),
                              read_minute(settings_, kScheduleOffMinuteSetting),
                              read_minute(settings_, kScheduleOnMinuteSetting),
                              settings_.read_setting(kScheduleOnWhileOccupiedSetting)};
  timeout_s_ = make_timeout_s(settings_.read_setting(kScreenTimeoutSetting));
  brightness_pct_ = make_brightness_pct(settings_.read_setting(kDisplayBrightnessSetting));
  auto_dim_s_ = make_auto_dim_s(settings_.read_setting(kAutoDimSetting));
  dim_by_pct_ = make_dim_by_pct(settings_.read_setting(kAutoDimLevelSetting));
  is_dim_in_sleep_hours_only_ = settings_.read_setting(kAutoDimSleepHoursOnlySetting);
  // The board starts at full: the first refresh gives it the stored level even when that is full too.
  set_shown_pct(static_cast<float>(brightness_pct_));
  refresh_backlight();
  post_tick_job();
}

void ScreenService::write_schedule(const DisplaySchedule& schedule) {
  schedule_ = schedule;
  (void)settings_.write_setting(kScheduleEnabledSetting, schedule.is_enabled);
  (void)settings_.write_setting(kScheduleOffMinuteSetting, static_cast<int32_t>(schedule.off_minute));
  (void)settings_.write_setting(kScheduleOnMinuteSetting, static_cast<int32_t>(schedule.on_minute));
  (void)settings_.write_setting(kScheduleOnWhileOccupiedSetting, schedule.is_on_while_occupied);
  refresh_backlight();
}

std::optional<uint16_t> ScreenService::get_local_minute() const {
  if (!is_clock_known()) return std::nullopt;
  const int32_t minute = get_local_minute_ ? get_local_minute_() : 0;
  return static_cast<uint16_t>(std::clamp<int32_t>(minute, 0, kMinutesPerDay - 1));
}

bool ScreenService::is_clock_known() const { return is_clock_known_ && is_clock_known_(); }

bool ScreenService::is_sleep_hours() const { return !is_screen_due_on(schedule_, get_local_minute()); }

void ScreenService::write_timeout_s(int32_t timeout_s) {
  timeout_s_ = make_timeout_s(timeout_s);
  (void)settings_.write_setting(kScreenTimeoutSetting, timeout_s_);
  refresh_backlight();
}

void ScreenService::set_brightness_pct(int32_t brightness_pct) {
  brightness_pct_ = make_brightness_pct(brightness_pct);
  set_level_preview_pct(brightness_pct_);  // the slider's own level
}

void ScreenService::write_brightness_pct(int32_t brightness_pct) {
  brightness_pct_ = make_brightness_pct(brightness_pct);
  (void)settings_.write_setting(kDisplayBrightnessSetting, brightness_pct_);
  level_preview_pct_.reset();
  refresh_backlight();
}

void ScreenService::set_level_preview_pct(int32_t level_pct) {
  level_preview_pct_ = make_brightness_pct(level_pct);
  refresh_backlight();
}

void ScreenService::write_auto_dim_s(int32_t auto_dim_s) {
  auto_dim_s_ = make_auto_dim_s(auto_dim_s);
  (void)settings_.write_setting(kAutoDimSetting, auto_dim_s_);
  refresh_backlight();
}

void ScreenService::write_dim_by_pct(int32_t dim_by_pct) {
  dim_by_pct_ = make_dim_by_pct(dim_by_pct);
  (void)settings_.write_setting(kAutoDimLevelSetting, dim_by_pct_);
  refresh_backlight();
}

void ScreenService::write_dim_in_sleep_hours_only(bool is_only) {
  is_dim_in_sleep_hours_only_ = is_only;
  (void)settings_.write_setting(kAutoDimSleepHoursOnlySetting, is_only);
  refresh_backlight();
}

void ScreenService::set_has_presence_sensor(bool has_sensor) {
  const Presence previous = get_presence();
  has_presence_sensor_ = has_sensor;
  sensor_presence_ = Presence::unknown;
  refresh_presence_backlight(previous);
}

// No value (Home Assistant or Wi-Fi down, the sensor unavailable or unknown) keeps the sensor's last real state: only
// an actual "off" may turn the screen off; a missing value never does.
Presence ScreenService::get_presence() const { return has_presence_sensor_ ? sensor_presence_ : Presence::unknown; }

void ScreenService::apply_presence_state(std::string_view state) {
  if (!has_presence_sensor_) return;
  const Presence previous = get_presence();
  const Presence next = to_presence(state);
  if (next == Presence::unknown) {  // no value: the last real state stays
    if (sensor_presence_ != Presence::unknown) {
      write_log("screen: presence sensor " + std::string(state) + ", kept " +
                std::string(to_presence_text(sensor_presence_)));
    }
    return;
  }
  // Someone came in: the screen wakes as for a touch, and the screen timeout counts from now.
  if (next == Presence::occupied && sensor_presence_ != Presence::occupied) arrived_ms_ = clock_.get_uptime_ms();
  // The room emptied: the screen timeout counts from now (or from a later touch).
  if (next == Presence::vacant && sensor_presence_ != Presence::vacant) vacant_since_ms_ = clock_.get_uptime_ms();
  sensor_presence_ = next;
  refresh_presence_backlight(previous);
}

void ScreenService::refresh_presence_backlight(Presence previous) {
  const Presence presence = get_presence();
  // Presence lost while the screen is on: the screen timeout starts over from now, as for an arrival, but a dark screen
  // stays dark.
  if (presence == Presence::unknown && previous != Presence::unknown) {
    unknown_since_ms_ = backlight_pct_ > 0 ? std::optional<int64_t>(clock_.get_uptime_ms()) : std::nullopt;
  }
  refresh_backlight();
}

void ScreenService::set_kept_on(bool is_kept_on) {
  if (is_kept_on == is_kept_on_) return;
  is_kept_on_ = is_kept_on;
  if (!is_kept_on_) {
    // Whoever just left the screen (‹ HOME at night) keeps it lit for the wake window, counted from their touch, as
    // esp32-music-display does when the light starts to keep the screen off.
    const int64_t last_touch_ms = clock_.get_uptime_ms() - get_touch_idle_ms_();
    wake_until_ms_ = std::max(wake_until_ms_, last_touch_ms + kWakeWindowMs);
  }
  write_log(is_kept_on_ ? "screen: kept on" : "screen: no longer kept on");
  refresh_backlight();
}

void ScreenService::start_wake() {
  woken_ms_ = clock_.get_uptime_ms();
  wake_until_ms_ = *woken_ms_ + kWakeWindowMs;
  refresh_backlight();
}

void ScreenService::start_alert_wake() {
  alert_woken_ms_ = clock_.get_uptime_ms();
  write_log("screen: alert wake");
  start_wake();
}

bool ScreenService::is_backlight_on() const { return backlight_pct_ > 0; }

bool ScreenService::is_backlight_dimmed() const { return backlight_pct_ > 0 && backlight_pct_ != undimmed_pct_; }

int32_t ScreenService::get_undimmed_pct() const { return brightness_pct_; }

void ScreenService::refresh_backlight() {
  const Presence presence = get_presence();
  const bool is_sleep_hours_now = is_sleep_hours();
  // Kept on (the session screen): rules 1 to 3 and 5 don't apply.
  const bool is_due_on = is_kept_on_ || !is_sleep_hours_now || is_kept_on_by_presence(schedule_, presence);
  const int64_t now_ms = clock_.get_uptime_ms();
  int64_t touch_idle_ms = get_touch_idle_ms_();
  // The sleep hours begin (OFF FROM, or the clock first set inside them) while the screen is lit: whoever touched it
  // last keeps it for the wake window from that touch, so it never goes black under a moving finger (whose release
  // would then press what is under it). New here; esp32-music-display went dark at once.
  if (is_sleep_hours_now && was_sleep_hours_ == false && backlight_pct_ > 0) {
    wake_until_ms_ = std::max(wake_until_ms_, now_ms - touch_idle_ms + kWakeWindowMs);
  }
  was_sleep_hours_ = is_sleep_hours_now;
  // An alert shows at the brightness (it must catch the eye) until a touch or the wake window's end.
  const bool is_alert_wake = alert_woken_ms_ && now_ms - *alert_woken_ms_ < kWakeWindowMs &&
                             now_ms - touch_idle_ms < *alert_woken_ms_;
  if (level_preview_pct_ && touch_idle_ms > kPreviewHoldMs) level_preview_pct_.reset();
  const int32_t undimmed_pct =
      is_alert_wake ? brightness_pct_ : level_preview_pct_ ? *level_preview_pct_ : get_undimmed_pct();
  // A touch while the wake window keeps the sleep hours lit restarts the window (owner on esp32-music-display: it went
  // dark while navigating the settings, 1–2 s after a touch). Only real touches since the window started count: an
  // arrival never wakes the sleep hours, and a touch from before the window opened doesn't either.
  if (const int64_t last_touch_ms = now_ms - touch_idle_ms;
      wake_until_ms_ > 0 && last_touch_ms >= wake_until_ms_ - kWakeWindowMs) {
    wake_until_ms_ = std::max(wake_until_ms_, last_touch_ms + kWakeWindowMs);
  }
  // Auto-dim counts from a touch or a wake (an alert), never an arrival (walking in at night lit it at the full
  // brightness, a stark jump from the lowest dim level; only a touch brings the brightness back).
  int64_t dim_idle_ms = touch_idle_ms;
  if (woken_ms_) dim_idle_ms = std::min(dim_idle_ms, now_ms - *woken_ms_);
  if (arrived_ms_) touch_idle_ms = std::min(touch_idle_ms, now_ms - *arrived_ms_);  // an arrival counts as a touch
  const BacklightSettings settings{.timeout_s = is_kept_on_ ? 0 : timeout_s_,
                                   .auto_dim_s = is_kept_on_ || is_alert_wake ? 0 : auto_dim_s_,
                                   .dim_by_pct = dim_by_pct_,
                                   .brightness_pct = undimmed_pct,
                                   .is_dim_in_sleep_hours_only = is_dim_in_sleep_hours_only_};
  int64_t presence_ms = touch_idle_ms;  // unknown without a grace: from the last touch
  if (presence == Presence::vacant) presence_ms = now_ms - vacant_since_ms_;
  if (presence == Presence::unknown && unknown_since_ms_) presence_ms = now_ms - *unknown_since_ms_;
  const int32_t backlight_pct = to_backlight_pct(settings, is_due_on, presence, presence_ms, touch_idle_ms, now_ms,
                                                 wake_until_ms_, is_sleep_hours_now, dim_idle_ms);
  const bool was_dimmed = is_backlight_dimmed();
  undimmed_pct_ = undimmed_pct;
  if (backlight_pct == backlight_pct_) return;
  const int32_t previous_pct = backlight_pct_;
  backlight_pct_ = backlight_pct;
  if (previous_pct > 0 && !was_dimmed && is_backlight_dimmed()) {
    write_log("screen: dimming to " + std::to_string(backlight_pct) + "%");
    start_fade(kDimFadeMs, true);
  } else if (was_dimmed && is_backlight_dimmed() && fade_ && fade_->is_dim) {
    // A new level in the middle of the dim fade: on to it in the time that was left.
    start_fade(std::max<int64_t>(kDimFadeStepMs, fade_->started_ms + fade_->length_ms - now_ms), true);
  } else {
    if (backlight_pct == 0) {
      write_log("screen: backlight off");
    } else if (previous_pct == 0) {
      write_log("screen: backlight on " + std::to_string(backlight_pct) + "%");
    }
    fade_.reset();
    set_shown_pct(static_cast<float>(backlight_pct));
  }
  if (on_backlight_changed) on_backlight_changed(backlight_pct > 0);
}

void ScreenService::set_shown_pct(float level_pct) {
  shown_pct_ = level_pct;
  if (set_backlight_) set_backlight_(level_pct);
}

void ScreenService::start_fade(int64_t length_ms, bool is_dim) {
  fade_ = Fade{shown_pct_, clock_.get_uptime_ms(), length_ms, is_dim};
  refresh_fade();
}

void ScreenService::refresh_fade() {
  if (!fade_) return;  // cut short: by a touch, the screen timeout or the sleep hours
  const int64_t elapsed_ms = clock_.get_uptime_ms() - fade_->started_ms;
  set_shown_pct(to_dim_fade_pct(fade_->from_pct, backlight_pct_, elapsed_ms, fade_->length_ms));
  if (elapsed_ms >= fade_->length_ms) {
    fade_.reset();
    return;
  }
  if (is_fade_job_posted_) return;
  is_fade_job_posted_ = true;
  scheduler_.post_delayed_job(kDimFadeStepMs, [this] {
    is_fade_job_posted_ = false;
    refresh_fade();
  });
}

void ScreenService::post_tick_job() {
  scheduler_.post_delayed_job(kScheduleTickMs, [this] {
    refresh_backlight();
    post_tick_job();
  });
}

void ScreenService::write_log(std::string_view line) const {
  if (log) log(line);
}

}  // namespace display
