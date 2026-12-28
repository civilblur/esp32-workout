// Copied from esp32-music-display tests/host/screen_schedule/schedule_service_test.cpp at 63816ace (the backlight
// and presence cases); changed: the clock handed in, this project's fakes (screen_test_support.h); the clock, time
// zone, rotation and toggle cases are left out; the light cases are in screen_service_light_test.cpp. New: kept on, the
// alert wake, the release of kept on, stored values, the log, the presence sensor's watch as watcher `display`, sent
// again and logged out.
#include "display/service/screen_service.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "display/screen_test_support.h"

using screen_test::report_presence;
using screen_test::ScreenFixture;
using screen_test::start_with_presence_sensor;

namespace {

constexpr int64_t kTimeoutMs = 10 * 60 * 1000;  // a 10 min screen timeout
constexpr int64_t kLongIdleMs = 99 * kTimeoutMs;  // no touch for long

}  // namespace

TEST_CASE("screen service turns the backlight off in the off range and wakes on tap") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.local_minute = 3 * 60;
  f.service.start();
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.backlight_pcts.empty());
  CHECK_FALSE(f.backlight_pcts.back());
  CHECK(f.service.is_sleep_hours());
  f.service.start_wake();
  CHECK(f.backlight_pcts.back());
  f.clock.uptime_ms += 30'000;
  f.touch_idle_ms = 30'000;  // no touch since the waking tap
  f.service.refresh_backlight();
  CHECK_FALSE(f.backlight_pcts.back());
}

TEST_CASE("screen service keeps the sleep hours lit while touched after the waking tap") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.local_minute = 3 * 60;
  f.service.start();
  f.service.refresh_backlight();
  f.service.start_wake();
  f.clock.uptime_ms += 28'000;  // touched 28 s after the waking tap
  f.touch_idle_ms = 0;
  f.service.refresh_backlight();
  f.clock.uptime_ms += 20'000;  // 48 s after the tap, 20 s after the touch: still lit
  f.touch_idle_ms = 20'000;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.clock.uptime_ms += 11'000;  // 31 s after the last touch: dark
  f.touch_idle_ms = 31'000;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service keeps the screen on until the clock is set") {
  ScreenFixture f;
  f.local_minute.reset();
  f.service.start();
  f.service.write_schedule({true, 0, 23 * 60 + 59});  // nearly all day
  CHECK(f.service.is_backlight_on());
  CHECK_FALSE(f.service.is_sleep_hours());
  CHECK_FALSE(f.service.is_clock_known());
  f.touch_idle_ms = 60'000;  // nobody touched it for a minute
  f.local_minute = 12 * 60;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service turns the backlight off after the screen timeout without a touch") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  f.touch_idle_ms = 29'999;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
  f.touch_idle_ms = 0;  // the waking tap
  f.service.start_wake();
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("screen service turns the screen off on its 1 s tick") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'000);
  CHECK_FALSE(f.service.is_backlight_on());
  CHECK(f.lines.back() == "screen: backlight off");
}

TEST_CASE("screen service keeps the off hours dark even when touched") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  (void)f.settings().write_setting(display::kScreenTimeoutSetting, 600);
  f.local_minute = 3 * 60;
  f.service.start();
  f.touch();
  CHECK_FALSE(f.service.is_backlight_on());
  CHECK(f.service.get_timeout_s() == 600);
}

TEST_CASE("screen service reads its stored values and any it doesn't know as the defaults") {
  ScreenFixture f;
  (void)f.store.write_string("brightness_pct", "5");
  (void)f.store.write_string("timeout_s", "42");
  (void)f.store.write_string("auto_dim_s", "60");
  (void)f.store.write_string("auto_dim_by_pct", "50");
  (void)f.store.write_string("dim_sleep_only", "1");
  (void)f.store.write_string("off_minute", "1500");
  (void)f.store.write_string("on_minute", "390");
  f.service.start();
  CHECK(f.service.get_brightness_pct() == 100);
  CHECK(f.service.get_timeout_s() == 0);
  CHECK(f.service.get_auto_dim_s() == 60);
  CHECK(f.service.get_dim_by_pct() == 50);
  CHECK(f.service.is_dim_in_sleep_hours_only());
  CHECK(f.service.get_schedule() == display::DisplaySchedule{false, 23 * 60, 6 * 60 + 30, false});
}

TEST_CASE("screen service stores what is written in NVS namespace display's keys") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(300);
  f.service.write_auto_dim_s(30);
  f.service.write_dim_by_pct(75);
  f.service.write_dim_in_sleep_hours_only(true);
  f.service.write_schedule({true, 22 * 60 + 15, 6 * 60, false});
  f.service.write_brightness_pct(45);
  CHECK(f.store.read_string("timeout_s").value() == "300");
  CHECK(f.store.read_string("auto_dim_s").value() == "30");
  CHECK(f.store.read_string("auto_dim_by_pct").value() == "75");
  CHECK(f.store.read_string("dim_sleep_only").value() == "1");
  CHECK(f.store.read_string("enabled").value() == "1");
  CHECK(f.store.read_string("off_minute").value() == "1335");
  CHECK(f.store.read_string("on_minute").value() == "360");
  CHECK(f.store.read_string("brightness_pct").value() == "45");
  f.service.write_timeout_s(42);  // not an option: always on
  CHECK(f.service.get_timeout_s() == 0);
}

TEST_CASE("screen service lights at the stored brightness, fades down after auto dim and undims on a touch") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 60);
  (void)f.settings().write_setting(display::kAutoDimSetting, 30);
  f.service.start();
  CHECK(f.backlight_pcts.back() == 60);
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  CHECK(f.backlight_pcts.back() == 60);  // the fade's start
  CHECK(f.service.is_backlight_dimmed());  // from its start, so a touch undims
  f.advance_ms(display::kDimFadeMs / 2);
  CHECK(f.backlight_pcts.back() < 60);
  CHECK(f.backlight_pcts.back() > display::kAutoDimPct);
  f.advance_ms(display::kDimFadeMs / 2);
  CHECK(f.backlight_pcts.back() == display::kAutoDimPct);
  f.touch_idle_ms = 0;  // the undimming touch
  f.service.start_wake();
  CHECK(f.backlight_pcts.back() == 60);
  f.service.write_brightness_pct(25);
  CHECK(f.backlight_pcts.back() == 25);
  CHECK(f.settings().read_setting(display::kDisplayBrightnessSetting) == 25);
}

TEST_CASE("screen service fades to DIM BY's share of the brightness") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 80);
  (void)f.settings().write_setting(display::kAutoDimSetting, 30);
  (void)f.settings().write_setting(display::kAutoDimLevelSetting, 50);
  f.service.start();
  f.idle_ms(30'000 + display::kDimFadeMs);
  CHECK(f.backlight_pcts.back() == 40);
}

TEST_CASE("screen service cuts the dim fade short on a touch and on the screen timeout") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  (void)f.settings().write_setting(display::kScreenTimeoutSetting, 30);
  f.service.start();
  const auto start_fade = [&f] {
    f.touch_idle_ms = 15'000;
    f.service.refresh_backlight();
    f.advance_ms(10'000);
    REQUIRE(f.backlight_pcts.back() < 100);
    REQUIRE(f.backlight_pcts.back() > display::kAutoDimPct);
  };
  start_fade();
  f.touch_idle_ms = 0;
  f.service.refresh_backlight();
  CHECK(f.backlight_pcts.back() == 100);
  f.advance_ms(200);  // a step left over from the fade changes nothing
  CHECK(f.backlight_pcts.back() == 100);
  start_fade();
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  f.advance_ms(200);
  CHECK(f.backlight_pcts.back() == 0);
}

TEST_CASE("screen service wakes a dark screen at the brightness at once, without a fade") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  (void)f.settings().write_setting(display::kScreenTimeoutSetting, 30);
  f.service.start();
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.start_wake();  // no touch: lit at the brightness (the wake window)
  CHECK(f.backlight_pcts.back() == 100);
}

TEST_CASE("screen service with SLEEP HOURS ONLY dims only in the sleep hours") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  (void)f.settings().write_setting(display::kAutoDimSleepHoursOnlySetting, true);
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.service.start();
  f.idle_ms(60'000);
  CHECK(f.backlight_pcts.back() == 100);  // midday: never dims
  f.local_minute = 3 * 60;
  f.service.start_wake();  // a tap in the night
  f.touch_idle_ms = 0;
  f.idle_ms(20'000);
  CHECK(f.service.is_backlight_dimmed());
}

TEST_CASE("screen service shows a slider's own level while it moves, and stores it on release") {
  ScreenFixture f;
  f.service.start();
  f.service.set_level_preview_pct(40);
  CHECK(f.backlight_pcts.back() == 40);
  CHECK(f.service.get_brightness_pct() == 100);  // not yet stored
  CHECK_FALSE(f.store.read_string("brightness_pct"));
  f.service.write_brightness_pct(40);
  CHECK(f.backlight_pcts.back() == 40);
  CHECK(f.settings().read_setting(display::kDisplayBrightnessSetting) == 40);
}

TEST_CASE("screen service ends a preview whose release got lost 2 s after the last touch") {
  ScreenFixture f;
  f.service.start();
  f.service.set_level_preview_pct(30);
  REQUIRE(f.backlight_pcts.back() == 30);
  f.idle_ms(display::kPreviewHoldMs + 1'000);
  CHECK(f.backlight_pcts.back() == 100);
}

// ---- Kept on and the alert wake (this project's) ----

TEST_CASE("kept on skips timeout, sleep and dim") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 70);
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  (void)f.settings().write_setting(display::kScreenTimeoutSetting, 30);
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  f.local_minute = 3 * 60;  // the sleep hours
  f.service.start();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.start_wake();  // the tap that woke it to open the session
  f.service.set_kept_on(true);
  CHECK(f.service.is_kept_on());
  f.idle_ms(10 * 60'000);  // a long rest without a touch
  CHECK(f.service.is_backlight_on());
  CHECK_FALSE(f.service.is_backlight_dimmed());
  CHECK(f.backlight_pcts.back() == 70);
}

TEST_CASE("kept on let go after a touch keeps the screen lit for the wake window") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.local_minute = 3 * 60;
  f.service.start();
  f.service.set_kept_on(true);
  f.idle_ms(5 * 60'000);
  f.touch_idle_ms = 0;  // ‹ HOME
  f.service.set_kept_on(false);
  CHECK(f.service.is_backlight_on());  // not black under the finger that just left the session
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("alert wake shows brightness until a touch") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 80);
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  f.service.start();
  f.idle_ms(15'000 + display::kDimFadeMs);
  REQUIRE(f.backlight_pcts.back() == display::kAutoDimPct);
  f.service.start_alert_wake(display::kWakeWindowMs);
  CHECK(f.backlight_pcts.back() == 80);
  CHECK_FALSE(f.service.is_backlight_dimmed());
  f.idle_ms(20'000);
  CHECK(f.backlight_pcts.back() == 80);  // still the alert's, though auto-dim's time has come
  f.idle_ms(10'100);  // the alert's 30 s are over: auto-dim again
  CHECK(f.service.is_backlight_dimmed());
}

// GLOSSARY "Alarm stops after": the rest's end holds the brightness that long (5, 10, 30 s), or until a touch. Auto-dim
// counts 15 s from the alert's wake: an alert shorter than that dims then, one longer holds until its end.
TEST_CASE("alert wake for a rest ends after its length, or at a touch") {
  for (const int64_t length_ms : {int64_t{5'000}, int64_t{10'000}, int64_t{30'000}}) {
    CAPTURE(length_ms);
    ScreenFixture f;
    (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 80);
    (void)f.settings().write_setting(display::kAutoDimSetting, 15);
    f.service.start();
    f.idle_ms(15'000 + display::kDimFadeMs);
    REQUIRE(f.service.is_backlight_dimmed());
    f.service.start_alert_wake(length_ms);
    CHECK(f.backlight_pcts.back() == 80);
    f.idle_ms(15'000 + 1'100);  // auto-dim's time from the wake
    CHECK(f.service.is_backlight_dimmed() == (length_ms < 15'000));  // the 30 s alert still holds the brightness
    f.idle_ms(15'000);  // past every length
    CHECK(f.service.is_backlight_dimmed());
  }
}

TEST_CASE("alert wake until a touch outlasts the wake window and ends at the touch") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 80);
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  f.service.start();
  f.idle_ms(15'000 + display::kDimFadeMs);
  f.service.start_alert_wake(display::kAlertUntilTouch);
  f.idle_ms(5 * 60'000);  // within the default screen timeout
  CHECK(f.backlight_pcts.back() == 80);
  CHECK_FALSE(f.service.is_backlight_dimmed());
  f.touch_idle_ms = 0;  // a tap
  f.idle_ms(15'000 + display::kDimFadeMs);
  CHECK(f.service.is_backlight_dimmed());  // auto-dim again after the tap
}

TEST_CASE("alert wake lights a screen that timed out") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.start_alert_wake(display::kWakeWindowMs);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(30'100);
  CHECK_FALSE(f.service.is_backlight_on());
}

// ---- Presence: the sensor's watch ----

TEST_CASE("screen service keeps the screen on while occupied and runs the screen timeout once vacant") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());  // occupied: no touch timeout
  report_presence(f, "off");
  f.clock.uptime_ms += kTimeoutMs - 1;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.clock.uptime_ms += 1;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
  report_presence(f, "on");  // arrival
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("screen service restarts the screen timeout on a touch while vacant") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  report_presence(f, "off");
  f.touch_idle_ms = 0;  // a touch long after the room emptied
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.touch_idle_ms = kTimeoutMs;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("vacant turns off with Screen off after Never after 30 s") {
  ScreenFixture f;
  start_with_presence_sensor(f);  // Screen off after: Never
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");  // vacant from now
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);  // the tick at 30 s
  CHECK_FALSE(f.service.is_backlight_on());  // no one there: no need to keep the screen on (owner, 2026-12-26)
  f.service.start_wake();  // a tap on the dark screen
  f.touch();
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());  // 30 s from the later of vacancy and the last touch
  f.idle_ms(2'000);  // to the first tick after 30 s
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("vacant beats the session hold") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.service.set_kept_on(true);  // the session screen
  report_presence(f, "on");
  f.idle_ms(5 * 60'000);
  REQUIRE(f.service.is_backlight_on());
  report_presence(f, "off");
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);
  CHECK_FALSE(f.service.is_backlight_on());  // 30 s after the room went vacant, kept on or not
  CHECK(f.service.is_kept_on());
  f.service.start_wake();
  f.touch();  // a touch later than the vacancy: 30 s from it
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(2'000);  // to the first tick after 30 s
  CHECK_FALSE(f.service.is_backlight_on());
  report_presence(f, "on");  // back: the session hold again
  f.idle_ms(10 * 60'000);
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("presence unavailable falls back to the timeout") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.idle_ms(2 * kTimeoutMs);  // occupied, no touch for far longer than the timeout
  REQUIRE(f.service.is_backlight_on());
  report_presence(f, "unavailable");
  CHECK(f.service.get_presence() == display::Presence::unknown);  // no kept "occupied"
  f.idle_ms(kTimeoutMs - 1'000);
  CHECK(f.service.is_backlight_on());  // the timeout counts from when presence became unknown, never dark at once
  f.idle_ms(1'000);
  CHECK_FALSE(f.service.is_backlight_on());
  report_presence(f, "on");  // unknown → on is an arrival: it wakes
  CHECK(f.service.is_backlight_on());
  f.service.set_kept_on(true);
  report_presence(f, "unavailable");
  f.idle_ms(2 * kTimeoutMs);
  CHECK(f.service.is_backlight_on());  // the session hold, as without a sensor
}

TEST_CASE("presence is unknown while Home Assistant is not connected, and an old on lights no room after a reconnect") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.idle_ms(2 * kTimeoutMs);
  REQUIRE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(1'000);  // the tick reads the status
  CHECK(f.service.get_presence() == display::Presence::unknown);
  f.idle_ms(kTimeoutMs - 1'000);
  CHECK(f.service.is_backlight_on());  // the timeout from when presence became unknown
  f.idle_ms(1'000);
  CHECK_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::connecting;
  f.idle_ms(1'000);
  CHECK(f.service.get_presence() == display::Presence::unknown);
  // Connected again: the sensor's old "on" may be out of date (the person left meanwhile); HaService sends the states
  // that changed again within the quiet window, so presence stays unknown until then.
  f.ha.status = home_assistant::HaStatus::connected;
  f.idle_ms(1'000);
  CHECK(f.service.get_presence() == display::Presence::unknown);
  CHECK_FALSE(f.service.is_backlight_on());  // the old on doesn't light the dark room
  report_presence(f, "off", true);  // the changed state sent again: the room emptied meanwhile
  CHECK(f.service.get_presence() == display::Presence::vacant);
  CHECK_FALSE(f.service.is_backlight_on());
  f.idle_ms(home_assistant::kHaQuietMs + kTimeoutMs);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("after a reconnect the sensor's unchanged state counts once the quiet window has passed") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(32'000);
  REQUIRE_FALSE(f.service.is_backlight_on());  // presence unknown: the timeout ran from when it became unknown
  f.ha.status = home_assistant::HaStatus::connected;
  f.idle_ms(1'000);  // the tick reads the status: the quiet window starts
  f.idle_ms(home_assistant::kHaQuietMs - 100);
  CHECK(f.service.get_presence() == display::Presence::unknown);
  CHECK_FALSE(f.service.is_backlight_on());
  f.idle_ms(1'100);  // the first tick after the window: nothing sent again, so the sensor's state hasn't changed
  CHECK(f.service.get_presence() == display::Presence::occupied);
  CHECK(f.service.is_backlight_on());  // someone is there: the timeout doesn't run
}

TEST_CASE("after a reconnect a state sent again within the quiet window counts at once") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(32'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::connected;
  // Someone came in while Home Assistant was away. A state sent again is no arrival, though that shows little here:
  // occupied stops the timeout anyway (GLOSSARY "Sent again").
  report_presence(f, "on", true);
  CHECK(f.service.get_presence() == display::Presence::occupied);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(home_assistant::kHaQuietMs + 10 * 60'000);
  CHECK(f.service.get_presence() == display::Presence::occupied);
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("Home Assistant drop while vacant falls back") {
  ScreenFixture f;
  start_with_presence_sensor(f);  // Screen off after: Never
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(1'000);
  CHECK(f.service.get_presence() == display::Presence::unknown);
  f.idle_ms(10 * 60'000);
  CHECK_FALSE(f.service.is_backlight_on());  // a dark screen stays dark, though Never keeps a lit one on
  f.ha.status = home_assistant::HaStatus::connected;
  f.idle_ms(1'000 + home_assistant::kHaQuietMs);  // nothing sent again in the quiet window: the sensor's off counts
  CHECK(f.service.get_presence() == display::Presence::vacant);
  CHECK_FALSE(f.service.is_backlight_on());  // vacant again on a dark screen: it stays dark
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(1'000);
  f.service.start_wake();  // a tap on the dark screen
  f.touch();
  f.idle_ms(5 * 60'000);
  CHECK(f.service.is_backlight_on());  // the other rules: Never keeps it on, not the vacant room's 30 s
  f.ha.status = home_assistant::HaStatus::connected;
  f.idle_ms(1'000 + home_assistant::kHaQuietMs);
  REQUIRE(f.service.get_presence() == display::Presence::vacant);
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());  // the vacancy counts from the quiet window's end
  f.idle_ms(1'100);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("Home Assistant drop keeps a dark vacant room dark, kept on or not, until a touch") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.service.set_kept_on(true);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(5 * 60'000);
  CHECK_FALSE(f.service.is_backlight_on());  // the session hold doesn't light it
  f.touch();  // the wake overlay's tap
  f.service.start_wake();
  f.idle_ms(5 * 60'000);
  CHECK(f.service.is_backlight_on());  // then the session hold keeps it on
}

TEST_CASE("the reference light turning on lights a screen held dark when the sensor went unavailable") {
  ScreenFixture f;
  f.service.start();
  f.service.set_watched({.presence = screen_test::make_option(screen_test::kSensorId, "Office presence"),
                         .light = screen_test::make_option(screen_test::kLightId, "Office")});
  screen_test::report_light(f, 0);  // by day: the light off doesn't keep the screen off
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  report_presence(f, "unavailable");  // vacant before on a dark screen: it stays dark
  f.idle_ms(5 * 60'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  screen_test::report_light(f, 200);  // someone walks in and turns the light on: an arrival
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("only a real off counts") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.service.set_kept_on(true);
  report_presence(f, "on");
  for (const char* state : {"unavailable", "unknown", "", "detected"}) {
    report_presence(f, state);
    CHECK(f.service.get_presence() == display::Presence::unknown);
    f.idle_ms(5 * 60'000);
    CHECK(f.service.is_backlight_on());
  }
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.idle_ms(5 * 60'000);
  CHECK(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::connected;
  f.idle_ms(1'000 + home_assistant::kHaQuietMs);
  CHECK(f.service.get_presence() == display::Presence::unknown);  // the sensor's last state was no value
  report_presence(f, "off");
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("alert wakes a vacant room") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 80);
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.start_alert_wake(display::kWakeWindowMs);  // rest end
  CHECK(f.backlight_pcts.back() == 80);  // the brightness, not the dim level
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);
  CHECK_FALSE(f.service.is_backlight_on());  // at most 30 s
}

TEST_CASE("screen service logged out of Home Assistant runs as without a sensor, and starts again from fresh states") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  REQUIRE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::logged_out;
  f.advance_ms(1'000);  // the tick reads the status
  CHECK(f.service.get_presence() == display::Presence::unknown);
  CHECK(f.service.is_backlight_on());  // presence lost while lit: the timeout counts from now
  CHECK(f.is_watched(screen_test::kSensorId));  // the choice is kept
  f.idle_ms(kTimeoutMs + 1'000);  // to the next tick
  CHECK_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::connected;  // logged in again: the subscription sends the state again
  report_presence(f, "on", true);
  CHECK(f.service.get_presence() == display::Presence::occupied);
}

TEST_CASE("screen service keeps a dark screen dark when presence becomes unknown") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.ha.status = home_assistant::HaStatus::logged_out;
  f.advance_ms(1'000);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("a presence state sent again after a reconnect is the sensor's value, and the same one changes nothing") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  report_presence(f, "off");
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  report_presence(f, "off", true);  // vacant all along: still vacant since then, still dark
  CHECK_FALSE(f.service.is_backlight_on());
  report_presence(f, "on", true);  // someone came in while Home Assistant was away
  CHECK(f.service.get_presence() == display::Presence::occupied);
}

TEST_CASE("set_watched watches the presence sensor as watcher display, and a new one instead of the old") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  CHECK(f.is_watched(screen_test::kSensorId));
  CHECK_FALSE(f.is_watched(screen_test::kSunId));  // sun.sun only with a light
  report_presence(f, "on");
  REQUIRE(f.service.get_presence() == display::Presence::occupied);
  f.service.set_watched({.presence = screen_test::make_option("binary_sensor.hall_motion", "Hall"), .light = {}});
  CHECK_FALSE(f.is_watched(screen_test::kSensorId));
  CHECK(f.is_watched("binary_sensor.hall_motion"));
  CHECK(f.service.get_presence() == display::Presence::unknown);  // until the new one reports
  f.service.set_watched({.presence = screen_test::make_option("binary_sensor.hall_motion", "Hall"), .light = {}});
  CHECK(f.ha.watches.size() == 1);
}

TEST_CASE("clearing the presence sensor stops its watch and runs the plain touch timeout from now") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "on");
  f.clock.uptime_ms = kLongIdleMs;  // the arrival long ago
  f.service.set_watched({});
  CHECK(f.service.is_backlight_on());  // the plain touch timeout again, from now
  f.clock.uptime_ms += kTimeoutMs;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
  CHECK(f.ha.watches.empty());
}

TEST_CASE("screen service keeps a dark screen dark when the sensor is cleared") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  report_presence(f, "off");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.set_watched({});
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service wakes the screen when someone arrives, as a touch, but not in the sleep hours") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  report_presence(f, "off");
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  report_presence(f, "on");
  CHECK(f.service.is_backlight_on());
  f.service.write_schedule({.is_enabled = true, .off_minute = 23 * 60, .on_minute = 7 * 60});
  f.local_minute = 3 * 60;
  report_presence(f, "off");
  report_presence(f, "on");
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service wakes at the dim level when someone arrives, at the brightness on a touch or an alert") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 60);
  (void)f.settings().write_setting(display::kAutoDimSetting, 30);
  start_with_presence_sensor(f);
  f.service.write_timeout_s(60);
  report_presence(f, "off");
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  report_presence(f, "on");
  CHECK(f.backlight_pcts.back() == display::kAutoDimPct);  // the arrival: lit, dimmed
  f.touch_idle_ms = 0;  // a touch
  f.service.refresh_backlight();
  CHECK(f.backlight_pcts.back() == 60);
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms += 600'000;
  f.service.refresh_backlight();  // the dim fade starts
  f.advance_ms(display::kDimFadeMs);
  REQUIRE(f.backlight_pcts.back() == display::kAutoDimPct);
  f.service.start_alert_wake(display::kWakeWindowMs);
  CHECK(f.backlight_pcts.back() == 60);
}

TEST_CASE("screen service keeps the sleep hours lit while someone is there, when set") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_schedule(
      {.is_enabled = true, .off_minute = 23 * 60, .on_minute = 7 * 60, .is_on_while_occupied = true});
  f.local_minute = 3 * 60;
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  report_presence(f, "on");
  CHECK(f.service.is_backlight_on());
  report_presence(f, "off");
  CHECK_FALSE(f.service.is_backlight_on());  // vacant: the sleep hours again, at once
  report_presence(f, "on");
  CHECK(f.service.is_backlight_on());  // an arrival wakes it
  CHECK(f.settings().read_setting(display::kScheduleOnWhileOccupiedSetting));
}

TEST_CASE("screen service without a sensor ignores presence states") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  report_presence(f, "on");
  CHECK(f.ha.watches.empty());
  CHECK(f.service.get_presence() == display::Presence::unknown);
  f.idle_ms(31'000);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("the sleep hours starting just after a touch keep the screen lit for the wake window") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.local_minute = 22 * 60 + 59;
  f.service.start();
  f.touch();  // someone is using the screen at 22:59
  f.idle_ms(5'000);
  f.local_minute = 23 * 60;  // OFF FROM
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());  // not black under the finger
  f.idle_ms(24'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);  // 30 s after the touch
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("the sleep hours starting long after the last touch turn the screen off at once") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  f.local_minute = 22 * 60 + 59;
  f.service.start();
  f.idle_ms(10 * 60'000);
  f.local_minute = 23 * 60;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("a lit screen that stops being due on keeps the wake window from the last touch") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  (void)f.settings().write_setting(display::kScheduleOnWhileOccupiedSetting, true);
  f.local_minute = 3 * 60;  // started in the sleep hours: no wake since
  start_with_presence_sensor(f);
  report_presence(f, "on");  // STAY ON WHILE SOMEONE IS THERE keeps the sleep hours lit
  REQUIRE(f.service.is_backlight_on());
  f.idle_ms(5 * 60'000);
  f.touch();

  SUBCASE("STAY ON WHILE SOMEONE IS THERE turned off") {
    display::DisplaySchedule schedule = f.service.get_schedule();
    schedule.is_on_while_occupied = false;
    f.service.write_schedule(schedule);
  }
  SUBCASE("the sensor cleared") { f.service.set_watched({}); }

  CHECK(f.service.is_backlight_on());  // not black under the finger
  f.idle_ms(29'000);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(1'100);  // 30 s after the touch
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("the presence sensor unavailable is told apart from no state yet, and each change is told") {
  ScreenFixture f;
  int changes = 0;
  f.service.on_presence_changed = [&changes] { ++changes; };
  f.service.start();
  CHECK_FALSE(f.service.has_presence_sensor());
  start_with_presence_sensor(f);  // start again does nothing; the sensor set
  CHECK(f.service.has_presence_sensor());
  CHECK_FALSE(f.service.is_presence_unavailable());  // no state yet: unknown, but not unavailable
  const int after_set = changes;
  report_presence(f, "on");
  CHECK(changes == after_set + 1);
  report_presence(f, "unavailable");
  CHECK(f.service.is_presence_unavailable());
  CHECK(changes == after_set + 2);
  report_presence(f, "unknown");  // still no value
  CHECK(f.service.is_presence_unavailable());
  report_presence(f, "off");
  CHECK_FALSE(f.service.is_presence_unavailable());
  CHECK(changes >= after_set + 3);
  const int before_drop = changes;
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.advance_ms(1'000);  // the tick reads the status: presence unknown
  CHECK(changes == before_drop + 1);
  CHECK_FALSE(f.service.is_presence_unavailable());  // Home Assistant away, not the sensor
  report_presence(f, "unavailable");
  f.ha.status = home_assistant::HaStatus::logged_out;
  f.advance_ms(1'000);
  CHECK_FALSE(f.service.is_presence_unavailable());  // logged out drops the states
  f.ha.status = home_assistant::HaStatus::connected;
  f.advance_ms(1'000);
  CHECK_FALSE(f.service.is_presence_unavailable());  // fresh states after the login
  f.service.set_watched({});
  CHECK_FALSE(f.service.has_presence_sensor());
}
