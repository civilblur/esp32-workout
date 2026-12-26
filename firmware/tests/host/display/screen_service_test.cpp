// Copied from esp32-music-display tests/host/screen_schedule/schedule_service_test.cpp at 63816ace (the backlight
// and presence cases); changed: ScreenService without Home Assistant (presence through apply_presence_state, the clock
// handed in), this project's fakes (one helper moves the clock and the scheduler together); the clock, time zone,
// rotation, toggle and light cases are left out (light follow: plan 6b). New: kept on, the alert wake, the release of
// kept on, stored values, the log.
#include "display/service/screen_service.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"

namespace {

struct ScreenFixture {
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  std::vector<float> backlight_pcts;
  std::vector<std::string> lines;
  int64_t touch_idle_ms = 0;
  std::optional<int32_t> local_minute = 12 * 60;  // nullopt: the clock not set
  display::ScreenService service{
      store,
      clock,
      scheduler,
      [this](float backlight_pct) { backlight_pcts.push_back(backlight_pct); },
      [this] { return touch_idle_ms; },
      [this] { return local_minute.has_value(); },
      [this] { return local_minute.value_or(0); }};

  ScreenFixture() {
    service.log = [this](std::string_view line) { lines.emplace_back(line); };
  }

  // Time goes on by ms, the scheduler's jobs (the 1 s tick, the fade's steps) running as they come due.
  void advance_ms(int64_t ms) {
    constexpr int64_t kStepMs = 100;
    for (int64_t done = 0; done < ms; done += kStepMs) {
      const int64_t step = std::min(kStepMs, ms - done);
      clock.uptime_ms += step;
      scheduler.advance_ms(static_cast<uint32_t>(step));
    }
  }
  // As advance_ms, and nobody touches the screen meanwhile.
  void idle_ms(int64_t ms) {
    constexpr int64_t kStepMs = 100;
    for (int64_t done = 0; done < ms; done += kStepMs) {
      const int64_t step = std::min(kStepMs, ms - done);
      touch_idle_ms += step;
      clock.uptime_ms += step;
      scheduler.advance_ms(static_cast<uint32_t>(step));
    }
  }
  void touch() {
    touch_idle_ms = 0;
    service.refresh_backlight();
  }
  shared::SettingsStore settings() { return shared::SettingsStore{store}; }
};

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
  f.service.start_alert_wake();
  CHECK(f.backlight_pcts.back() == 80);
  CHECK_FALSE(f.service.is_backlight_dimmed());
  f.idle_ms(20'000);
  CHECK(f.backlight_pcts.back() == 80);  // still the alert's, though auto-dim's time has come
  f.idle_ms(10'100);  // the alert's 30 s are over: auto-dim again
  CHECK(f.service.is_backlight_dimmed());
}

TEST_CASE("alert wake lights a screen that timed out") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  f.idle_ms(31'000);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.start_alert_wake();
  CHECK(f.service.is_backlight_on());
  f.idle_ms(30'100);
  CHECK_FALSE(f.service.is_backlight_on());
}

// ---- Presence (plan 6b plugs the sensor in) ----

namespace {

void start_with_presence_sensor(ScreenFixture& f) {
  f.service.start();
  f.service.set_has_presence_sensor(true);
}

}  // namespace

TEST_CASE("screen service keeps the screen on while occupied and runs the screen timeout once vacant") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  f.service.apply_presence_state("on");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());  // occupied: no touch timeout
  f.service.apply_presence_state("off");
  f.clock.uptime_ms += kTimeoutMs - 1;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.clock.uptime_ms += 1;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
  f.service.apply_presence_state("on");  // arrival
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("screen service restarts the screen timeout on a touch while vacant") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.service.apply_presence_state("off");
  f.touch_idle_ms = 0;  // a touch long after the room emptied
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  f.touch_idle_ms = kTimeoutMs;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service keeps Always on on with a vacant room") {
  ScreenFixture f;
  start_with_presence_sensor(f);  // the screen timeout: Always on
  f.touch_idle_ms = kLongIdleMs;
  f.service.apply_presence_state("off");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("presence unavailable keeps occupied") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  f.service.apply_presence_state("on");
  f.clock.uptime_ms = kLongIdleMs;  // occupied, no touch (nor arrival) for far longer than the timeout
  f.service.refresh_backlight();
  REQUIRE(f.service.is_backlight_on());
  f.service.apply_presence_state("unavailable");
  f.clock.uptime_ms += 2 * kTimeoutMs;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_on());
  CHECK(f.service.get_presence() == display::Presence::occupied);
  f.service.apply_presence_state("off");  // a real "off": the timeout runs from now
  f.clock.uptime_ms += kTimeoutMs;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service keeps a dark screen dark when the sensor is cleared") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(10 * 60);
  f.touch_idle_ms = kLongIdleMs;
  f.service.apply_presence_state("off");
  f.clock.uptime_ms = kLongIdleMs;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.set_has_presence_sensor(false);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service wakes the screen when someone arrives, as a touch, but not in the sleep hours") {
  ScreenFixture f;
  start_with_presence_sensor(f);
  f.service.write_timeout_s(30);
  f.service.apply_presence_state("off");
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.apply_presence_state("on");
  CHECK(f.service.is_backlight_on());
  f.service.write_schedule({.is_enabled = true, .off_minute = 23 * 60, .on_minute = 7 * 60});
  f.local_minute = 3 * 60;
  f.service.apply_presence_state("off");
  f.service.apply_presence_state("on");
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service wakes at the dim level when someone arrives, at the brightness on a touch or an alert") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 60);
  (void)f.settings().write_setting(display::kAutoDimSetting, 30);
  start_with_presence_sensor(f);
  f.service.write_timeout_s(60);
  f.service.apply_presence_state("off");
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms = 600'000;
  f.service.refresh_backlight();
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.service.apply_presence_state("on");
  CHECK(f.backlight_pcts.back() == display::kAutoDimPct);  // the arrival: lit, dimmed
  f.touch_idle_ms = 0;  // a touch
  f.service.refresh_backlight();
  CHECK(f.backlight_pcts.back() == 60);
  f.touch_idle_ms = 600'000;
  f.clock.uptime_ms += 600'000;
  f.service.refresh_backlight();  // the dim fade starts
  f.advance_ms(display::kDimFadeMs);
  REQUIRE(f.backlight_pcts.back() == display::kAutoDimPct);
  f.service.start_alert_wake();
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
  f.service.apply_presence_state("on");
  CHECK(f.service.is_backlight_on());
  f.service.apply_presence_state("off");
  CHECK_FALSE(f.service.is_backlight_on());  // vacant: the sleep hours again, at once
  f.service.apply_presence_state("on");
  CHECK(f.service.is_backlight_on());  // an arrival wakes it
  CHECK(f.settings().read_setting(display::kScheduleOnWhileOccupiedSetting));
}

TEST_CASE("screen service without a sensor ignores presence states") {
  ScreenFixture f;
  f.service.start();
  f.service.write_timeout_s(30);
  f.service.apply_presence_state("on");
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
