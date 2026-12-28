// Copied from esp32-music-display components/screen_schedule/src/service/schedule_service.cpp at 63816ace (the
// backlight half: refresh_backlight_level, both fades, the wake window, the alert wake, presence, light follow and the
// slider's preview); changed: no clock, time zone or rotation; the choices handed in (set_watched, never stored here),
// one watcher name for all three watches, night from sun.sun (was is_sun_down), Home Assistant's status read on the
// tick (was set_ha_connected; logged out drops the states), states sent again are no arrival, the log through a port;
// presence unknown while Home Assistant is not connected or the sensor has no value (was: the last real state kept) and
// after a reconnect until a state or the quiet window, a dark vacant room kept dark when presence becomes unknown (an
// arrival ends that), the wake window whenever a lit screen stops being due on (was: the light's keep-off only); new:
// kept on (the session screen), a vacant room turning the screen off even while kept on or with Never (owner
// 2026-12-26), no auto-dim during an alert wake, the reference max preview, what the Presence sensor page reads
// (is_presence_unavailable, on_presence_changed). The rotation came back on 2026-12-28 (GLOSSARY "Screen rotation"):
// read when made, not applied by start (the device turns the picture before the boot screen), turned at each write.
#include "display/service/screen_service.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "display/model/screen_rotation.h"
#include "display/model/screen_timeout.h"

namespace display {
namespace {

uint16_t read_minute(const shared::SettingsStore& settings, const shared::Setting<int32_t>& setting) {
  const int32_t minute = settings.read_setting(setting);
  return static_cast<uint16_t>(minute >= 0 && minute < kMinutesPerDay ? minute : setting.default_value);
}

std::string to_pct_text(int32_t pct) { return std::to_string(pct) + "%"; }

}  // namespace

ScreenService::ScreenService(home_assistant::HaConnection& connection, shared::KvStore& store, shared::Clock& clock,
                             shared::Scheduler& scheduler, std::function<void(float)> set_backlight,
                             std::function<int64_t()> get_touch_idle_ms, std::function<bool()> is_clock_known,
                             std::function<int32_t()> get_local_minute)
    : connection_(connection),
      settings_(store),
      clock_(clock),
      scheduler_(scheduler),
      set_backlight_(std::move(set_backlight)),
      get_touch_idle_ms_(std::move(get_touch_idle_ms)),
      is_clock_known_(std::move(is_clock_known)),
      get_local_minute_(std::move(get_local_minute)),
      rotation_deg_(read_rotation_deg(settings_)) {}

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
  relative_.least_pct = make_least_pct(settings_.read_setting(kScreenFloorSetting));
  relative_.off_choice = make_light_off_choice(settings_.read_setting(kLightOffScreenOffSetting));
  ha_status_ = connection_.get_status();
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

// A failed save still turns the picture: it lasts until a restart (as the theme), and says so in the log.
void ScreenService::write_rotation_deg(int32_t rotation_deg) {
  rotation_deg_ = make_rotation_deg(rotation_deg);
  if (!settings_.write_setting(kScreenRotationSetting, rotation_deg_)) write_log("screen: rotation not saved");
  write_log("screen: rotation " + std::to_string(rotation_deg_));
  if (set_rotation) set_rotation(rotation_deg_);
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

void ScreenService::set_watched(const HaChoices& choices) {
  const Presence previous = get_presence();
  const std::string presence_id = choices.presence ? std::string(choices.presence->entity_id) : std::string();
  const std::string light_id = choices.light ? std::string(choices.light->entity_id) : std::string();
  const auto to_watched_ids = [](const std::string& presence, const std::string& light) {
    return std::array<std::string, 3>{presence, light, light.empty() ? std::string() : std::string(kSunEntityId)};
  };
  const std::array<std::string, 3> old_ids = to_watched_ids(presence_entity_id_, light_entity_id_);
  const std::array<std::string, 3> new_ids = to_watched_ids(presence_id, light_id);
  for (const std::string& id : old_ids) {  // no longer watched in any role
    if (!id.empty() && std::find(new_ids.begin(), new_ids.end(), id) == new_ids.end()) {
      connection_.stop_entity_watch(id, kScreenWatcher);
    }
  }
  const bool is_presence_new = presence_id != presence_entity_id_;
  const bool is_light_new = light_id != light_entity_id_;
  const bool is_sun_new = light_entity_id_.empty() && !light_id.empty();
  const int32_t reference_max_pct = make_strongest_pct(choices.reference_max_pct);
  const bool is_reference_max_new = reference_max_pct != relative_.strongest_pct;
  presence_entity_id_ = presence_id;
  light_entity_id_ = light_id;
  relative_.strongest_pct = reference_max_pct;
  if (is_presence_new) {
    sensor_presence_ = Presence::unknown;  // a new sensor counts from its first state; none: the plain touch timeout
    is_presence_reported_ = false;
    if (!presence_id.empty()) start_watch(presence_id);
  }
  if (is_light_new) {
    light_.reset();
    is_light_reported_ = false;
    if (!light_id.empty()) start_watch(light_id);
  }
  if (light_id.empty()) is_night_ = false;
  if (is_sun_new) start_watch(kSunEntityId);
  if (is_reference_max_new) level_preview_pct_.reset();  // the reference max slider's release
  if (is_presence_new) write_log(presence_id.empty() ? "screen: no presence sensor" : "screen: presence sensor set");
  if (is_light_new || (is_reference_max_new && !light_id.empty())) {
    write_log(light_id.empty() ? "screen: no light follow"
                               : "screen: light follow, reference max " + to_pct_text(reference_max_pct));
  }
  refresh_presence_backlight(previous, is_light_new || is_reference_max_new);
  if (is_light_new && on_relative_light_changed) on_relative_light_changed();
}

void ScreenService::start_watch(std::string_view entity_id) {
  connection_.start_entity_watch(
      entity_id, [this](const home_assistant::EntityState& entity) { apply_entity_state(entity); }, kScreenWatcher);
}

// One entity may be in more than one role; logged out, nothing is taken (fresh states after the next login).
void ScreenService::apply_entity_state(const home_assistant::EntityState& entity) {
  refresh_ha_status();
  if (ha_status_ == home_assistant::HaStatus::logged_out) return;
  const std::string_view entity_id{entity.entity_id};
  if (!presence_entity_id_.empty() && entity_id == presence_entity_id_) apply_presence_state(entity);
  if (!light_entity_id_.empty() && entity_id == light_entity_id_) apply_light_state(entity);
  if (!light_entity_id_.empty() && entity_id == kSunEntityId) apply_sun_state(entity);
}

void ScreenService::refresh_ha_status() {
  const home_assistant::HaStatus status = connection_.get_status();
  if (status != ha_status_) apply_ha_status(status);
  if (quiet_until_ms_ && clock_.get_uptime_ms() >= *quiet_until_ms_) end_quiet_window();
}

void ScreenService::apply_ha_status(home_assistant::HaStatus status) {
  const Presence previous = get_presence();  // before the status changes it
  const bool was_connected = ha_status_ == home_assistant::HaStatus::connected;
  ha_status_ = status;
  const bool is_connected = status == home_assistant::HaStatus::connected;
  // Connected (again): the sensor's last state may be out of date, and HaService sends again within kHaQuietMs only the
  // states that changed meanwhile; until one comes or the window ends presence stays unknown.
  if (is_connected) {
    quiet_until_ms_ = clock_.get_uptime_ms() + home_assistant::kHaQuietMs;
  } else {
    quiet_until_ms_.reset();
  }
  if (status == home_assistant::HaStatus::logged_out) {
    // As without sensors (a stuck last state could keep the screen lit or dark for good); the choices stay.
    const bool had_states = sensor_presence_ != Presence::unknown || light_ || is_night_;
    sensor_presence_ = Presence::unknown;
    is_presence_reported_ = false;
    light_.reset();
    is_light_reported_ = false;
    is_night_ = false;
    if (had_states) write_log("screen: Home Assistant logged out, no presence or light until a login");
    refresh_presence_backlight(previous, true);
    if (!presence_entity_id_.empty() && on_presence_changed) on_presence_changed();
    if (!light_entity_id_.empty() && on_relative_light_changed) on_relative_light_changed();
    return;
  }
  if (was_connected == is_connected) return;
  // Presence is unknown while not connected (owner 2026-12-26: don't assume the sensor's last state), and connected
  // again until the sensor's state or the end of the quiet window (end_quiet_window).
  if (!presence_entity_id_.empty()) {
    write_log(is_connected ? "screen: Home Assistant connected, presence unknown until the sensor's state"
                           : "screen: Home Assistant not connected, presence unknown");
  }
  refresh_presence_backlight(previous);
  if (!presence_entity_id_.empty() && on_presence_changed) on_presence_changed();
  if (!light_entity_id_.empty() && on_relative_light_changed) on_relative_light_changed();  // its availability
}

// The quiet window ended with no state for the sensor: it didn't change while Home Assistant was away, so its last
// state counts again (from unknown, as any state that arrives).
void ScreenService::end_quiet_window() {
  const Presence previous = get_presence();
  quiet_until_ms_.reset();
  if (presence_entity_id_.empty()) return;
  const std::string presence_text{to_presence_text(get_presence())};
  write_log("screen: presence " + presence_text + ", unchanged while Home Assistant was away");
  refresh_presence_backlight(previous);
  if (on_presence_changed) on_presence_changed();
}

// No value (Home Assistant not connected, the sensor unavailable or unknown, the quiet window after a connect) is
// unknown, never the last state (owner 2026-12-26): only an actual "off" may turn the screen off, and the other rules
// apply meanwhile.
Presence ScreenService::get_presence() const {
  if (presence_entity_id_.empty() || ha_status_ != home_assistant::HaStatus::connected || quiet_until_ms_) {
    return Presence::unknown;
  }
  return sensor_presence_;
}

bool ScreenService::is_presence_unavailable() const {
  return !presence_entity_id_.empty() && ha_status_ == home_assistant::HaStatus::connected && !quiet_until_ms_ &&
         is_presence_reported_ && sensor_presence_ == Presence::unknown;
}

void ScreenService::apply_presence_state(const home_assistant::EntityState& entity) {
  const Presence previous = get_presence();
  quiet_until_ms_.reset();  // the sensor's state now (sent again or not)
  const Presence next = to_presence(entity.state);
  if (next == Presence::unknown && sensor_presence_ != Presence::unknown) {  // no value: unknown, nothing kept
    write_log("screen: presence sensor " + std::string(entity.state) + ", presence unknown");
  }
  // Someone came in: the screen wakes as for a touch, and the screen timeout counts from now. A state sent again
  // after a reconnect is not a change from outside (GLOSSARY "Sent again"): no arrival.
  if (next == Presence::occupied && sensor_presence_ != Presence::occupied && !entity.is_resent) {
    arrived_ms_ = clock_.get_uptime_ms();
  }
  sensor_presence_ = next;
  is_presence_reported_ = true;
  refresh_presence_backlight(previous);
  if (on_presence_changed) on_presence_changed();
}

void ScreenService::refresh_presence_backlight(Presence previous, bool is_light_change) {
  const Presence presence = get_presence();
  const int64_t now_ms = clock_.get_uptime_ms();
  const bool is_lit = backlight_pct_ > 0;
  // Presence lost while the screen is on: the screen timeout starts over from now, as for an arrival, but a dark screen
  // stays dark; one a vacant room turned off stays dark until a touch, even with Never or kept on.
  if (presence == Presence::unknown && previous != Presence::unknown) {
    unknown_since_ms_ = is_lit ? std::optional<int64_t>(now_ms) : std::nullopt;
    if (previous == Presence::vacant && !is_lit) dark_held_since_ms_ = now_ms;
  }
  // The room emptied: the screen timeout counts from now (or from a later touch). Vacant again after unknown on a dark
  // screen (since when is not known): from the last touch, so it stays dark.
  if (presence == Presence::vacant && previous != Presence::vacant) {
    vacant_since_ms_ = previous == Presence::occupied || is_lit ? now_ms : 0;
  }
  if (!is_started_) return;  // start gives the first level
  const int32_t previous_pct = backlight_pct_;
  refresh_backlight_level(is_light_change);
  // Off is logged by refresh_backlight_level (the screen timeout runs out on a tick, not on a presence change).
  if (presence == previous || backlight_pct_ == previous_pct || backlight_pct_ == 0) return;
  write_log("screen: presence " + std::string(to_presence_text(presence)) + ", backlight " +
            to_pct_text(backlight_pct_));
}

void ScreenService::apply_light_state(const home_assistant::EntityState& entity) {
  const std::optional<LightReading> reading =
      to_light_reading(entity.state, home_assistant::get_entity_attribute(entity, "brightness"),
                       home_assistant::get_entity_attribute(entity, "supported_color_modes"));
  if (!reading) {  // no value: the last real level stays, as for presence
    if (is_light_reported_) write_log("screen: light " + std::string(entity.state) + ", level kept");
    is_light_reported_ = false;
  } else {
    // Turned on: as an arrival, so a screen dark since the light went off lights up; not when only sent again after a
    // reconnect (GLOSSARY "Sent again"). A new level alone doesn't wake.
    if (light_ && light_->level_pct == 0 && reading->level_pct > 0 && !entity.is_resent) {
      arrived_ms_ = clock_.get_uptime_ms();
    }
    if (!light_ || !is_light_reported_ || (light_->level_pct == 0) != (reading->level_pct == 0)) {
      write_log("screen: light reports " + to_pct_text(reading->level_pct));
    }
    light_ = reading;
    is_light_reported_ = true;
    if (is_started_) refresh_backlight_level(true);
  }
  if (on_relative_light_changed) on_relative_light_changed();
}

void ScreenService::apply_sun_state(const home_assistant::EntityState& entity) {
  const bool is_night = std::string_view{entity.state} == kNightState;
  if (is_night == is_night_) return;
  is_night_ = is_night;
  write_log(is_night_ ? "screen: night" : "screen: day");
  if (is_started_) refresh_backlight_level(true);
}

bool ScreenService::is_light_off_at_night() const {
  return !light_entity_id_.empty() && light_ && light_->level_pct == 0 && is_night_;
}

bool ScreenService::is_kept_off_by_light() const {
  return is_light_off_at_night() && is_off_with_light(relative_, 0, true);
}

int32_t ScreenService::get_relative_pct(const RelativeBrightness& relative) const {
  if (light_entity_id_.empty() || !light_) return brightness_pct_;
  return to_relative_pct(relative, brightness_pct_, light_->level_pct, is_light_off_at_night());
}

int32_t ScreenService::get_undimmed_pct() const { return get_relative_pct(relative_); }

void ScreenService::write_screen_floor_pct(int32_t floor_pct) {
  relative_.least_pct = make_least_pct(floor_pct);
  (void)settings_.write_setting(kScreenFloorSetting, relative_.least_pct);
  level_preview_pct_.reset();
  refresh_backlight_level(true);
}

void ScreenService::write_light_off_screen_off(bool is_screen_off) {
  relative_.off_choice = make_light_off_choice(is_screen_off);
  (void)settings_.write_setting(kLightOffScreenOffSetting, is_screen_off);
  refresh_backlight_level(true);
}

void ScreenService::set_reference_max_preview_pct(int32_t reference_max_pct) {
  RelativeBrightness relative = relative_;
  relative.strongest_pct = make_strongest_pct(reference_max_pct);
  set_level_preview_pct(get_relative_pct(relative));
}

RelativeNow ScreenService::get_relative_now() const {
  return {.light = light_,
          .is_light_available = connection_.get_status() == home_assistant::HaStatus::connected && is_light_reported_,
          .is_kept_off = is_kept_off_by_light(),
          .screen_pct = get_undimmed_pct()};
}

void ScreenService::set_kept_on(bool is_kept_on) {
  if (is_kept_on == is_kept_on_) return;
  is_kept_on_ = is_kept_on;
  // Whoever just left the screen (‹ HOME at night) keeps it lit for the wake window from their touch (a screen that
  // stops being due on, refresh_backlight_level).
  write_log(is_kept_on_ ? "screen: kept on" : "screen: no longer kept on");
  refresh_backlight();
}

void ScreenService::start_wake() {
  woken_ms_ = clock_.get_uptime_ms();
  wake_until_ms_ = *woken_ms_ + kWakeWindowMs;
  refresh_backlight();
}

void ScreenService::start_alert_wake(int64_t length_ms) {
  alert_woken_ms_ = clock_.get_uptime_ms();
  alert_length_ms_ = std::max<int64_t>(length_ms, kAlertUntilTouch);
  write_log("screen: alert wake");
  start_wake();
}

bool ScreenService::is_backlight_on() const { return backlight_pct_ > 0; }

bool ScreenService::is_backlight_dimmed() const { return backlight_pct_ > 0 && backlight_pct_ != undimmed_pct_; }

void ScreenService::refresh_backlight() { refresh_backlight_level(false); }

void ScreenService::refresh_backlight_level(bool is_light_change) {
  const Presence presence = get_presence();
  const bool is_sleep_hours_now = is_sleep_hours();
  const bool is_kept_off_by_light_now = is_kept_off_by_light();
  const int64_t now_ms = clock_.get_uptime_ms();
  int64_t touch_idle_ms = get_touch_idle_ms_();
  if (dark_held_since_ms_ && (presence != Presence::unknown || now_ms - touch_idle_ms >= *dark_held_since_ms_ ||
                              (arrived_ms_ && *arrived_ms_ >= *dark_held_since_ms_))) {
    dark_held_since_ms_.reset();  // a touch, an arrival (the reference light turned on), or presence known again
  }
  // Kept on (the session screen): the sleep hours, the light's off, the screen timeout (not a vacant room's) and
  // auto-dim don't apply; light follow still gives the level.
  const bool is_due_on =
      !dark_held_since_ms_ &&
      (is_kept_on_ ||
       ((!is_sleep_hours_now || is_kept_on_by_presence(schedule_, presence)) && !is_kept_off_by_light_now));
  // A lit screen stops being due on, for any reason (the sleep hours begin or the clock is first set inside them, the
  // light starts to keep it off, STAY ON WHILE SOMEONE IS THERE turned off or the sensor cleared or vacant in the sleep
  // hours, kept on let go): whoever touched it last keeps it for the wake window from that touch, so it never goes
  // black under a moving finger (whose release would then press what is under it). esp32-music-display did this for
  // the light only.
  if (was_due_on_ && !is_due_on && backlight_pct_ > 0) {
    wake_until_ms_ = std::max(wake_until_ms_, now_ms - touch_idle_ms + kWakeWindowMs);
  }
  was_due_on_ = is_due_on;
  // An alert shows at the brightness (it must catch the eye) until a touch or the wake window's end.
  const bool is_alert_wake =
      alert_woken_ms_ && (alert_length_ms_ == kAlertUntilTouch || now_ms - *alert_woken_ms_ < alert_length_ms_) &&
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
  const BacklightSettings settings{.timeout_s = to_applied_timeout_s(presence, timeout_s_, is_kept_on_),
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
  const bool is_undimmed_new = undimmed_pct != undimmed_pct_;
  undimmed_pct_ = undimmed_pct;
  if (backlight_pct == backlight_pct_) return;
  const int32_t previous_pct = backlight_pct_;
  backlight_pct_ = backlight_pct;
  // The light gave the level: a lit screen fades to it, and so does one the light itself turned on.
  const bool is_follow_change = !is_alert_wake && !level_preview_pct_ &&
                                (is_light_change || (light_ && is_undimmed_new && previous_pct > 0));
  if (previous_pct > 0 && !was_dimmed && is_backlight_dimmed()) {
    write_log("screen: dimming to " + to_pct_text(backlight_pct));
    start_fade(kDimFadeMs, true);
  } else if (was_dimmed && is_backlight_dimmed() && fade_ && fade_->is_dim) {
    // A new level in the middle of the dim fade: on to it in the time that was left, at least the follow fade's.
    start_fade(std::max(kFollowFadeMs, fade_->started_ms + fade_->length_ms - now_ms), true);
  } else if (backlight_pct > 0 && is_follow_change) {
    if (previous_pct == 0) write_log("screen: backlight on " + to_pct_text(backlight_pct));
    start_fade(kFollowFadeMs, false);
  } else {
    if (backlight_pct == 0) {
      write_log(is_kept_off_by_light_now && !is_sleep_hours_now ? "screen: light off at night, backlight off"
                                                                 : "screen: backlight off");
    } else if (previous_pct == 0) {
      write_log("screen: backlight on " + to_pct_text(backlight_pct));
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
    if (!fade_->is_dim && light_) {  // once it lands, not each step of a dragged slider
      write_log("screen: light " + to_pct_text(light_->level_pct) + ", level " + to_pct_text(backlight_pct_));
    }
    fade_.reset();
    return;
  }
  if (is_fade_job_posted_) return;
  is_fade_job_posted_ = true;
  scheduler_.post_delayed_job(fade_->is_dim ? kDimFadeStepMs : kFollowFadeStepMs, [this] {
    is_fade_job_posted_ = false;
    refresh_fade();
  });
}

void ScreenService::post_tick_job() {
  scheduler_.post_delayed_job(kScheduleTickMs, [this] {
    refresh_ha_status();
    refresh_backlight();
    post_tick_job();
  });
}

void ScreenService::write_log(std::string_view line) const {
  if (log) log(line);
}

}  // namespace display
