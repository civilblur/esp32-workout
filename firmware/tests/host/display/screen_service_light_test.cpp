// Copied from esp32-music-display tests/host/screen_schedule/schedule_service_test.cpp at 63816ace (the light cases);
// changed: sun.sun's state for night (its is_sun_down was a function), the light's watch as watcher `display`, this
// project's fakes (screen_test_support.h). New: the follow fade with auto-dim set, the wake window when the light goes
// off just after a touch, sun.sun unknown, kept on with a light, sent again, Home Assistant's status, the screen floor
// and toggle writes, the reference max preview.
#include <doctest/doctest.h>

#include <string>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "display/screen_test_support.h"

using screen_test::finish_fade;
using screen_test::kLightId;
using screen_test::kSunId;
using screen_test::make_option;
using screen_test::report_light;
using screen_test::report_light_state;
using screen_test::report_sun;
using screen_test::ScreenFixture;
using screen_test::start_with_light;

namespace {

const display::HaChoices kOfficeLight{.presence = {}, .light = make_option(kLightId, "Office")};

}  // namespace

TEST_CASE("screen service fades to the light's level in a second, which isn't auto-dim") {
  ScreenFixture f;
  start_with_light(f);
  CHECK(f.backlight_pcts.back() == 75);  // the light hasn't reported: the brightness
  CHECK(f.is_watched(kLightId));
  CHECK(f.is_watched(kSunId));
  report_light(f, 115);  // 45 %
  CHECK(f.backlight_pcts.back() == 75);  // the fade's start
  CHECK_FALSE(f.service.is_backlight_dimmed());
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 50);
  CHECK(f.lines.back() == "screen: light 45%, level 50%");
  report_light(f, 255);
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 75);
  f.service.set_watched({});
  CHECK(f.ha.watches.empty());  // the light and sun.sun
}

TEST_CASE("light change follows in one second with auto-dim set") {
  ScreenFixture f;
  start_with_light(f);
  f.touch_idle_ms = 0;
  f.service.write_auto_dim_s(60);
  report_light(f, 255);
  f.advance_ms(display::kFollowFadeMs);
  REQUIRE(f.backlight_pcts.back() == 75);
  report_light(f, 115);
  CHECK_FALSE(f.service.is_backlight_dimmed());
  f.advance_ms(display::kFollowFadeMs / 2);
  CHECK(f.backlight_pcts.back() < 70);  // halfway in a second, not 1/120 of the way in a minute
  f.advance_ms(display::kFollowFadeMs / 2);
  CHECK(f.backlight_pcts.back() == 50);
  CHECK_FALSE(f.service.is_backlight_dimmed());  // against the followed level, not the brightness
  CHECK(f.service.get_backlight_pct() == 50);
}

TEST_CASE("screen service auto-dims from the light's level over a minute, and a touch brings that level back") {
  ScreenFixture f;
  start_with_light(f);
  f.touch_idle_ms = 0;
  f.service.write_dim_by_pct(50);
  f.service.write_auto_dim_s(30);
  report_light(f, 115);
  finish_fade(f);
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  CHECK(f.service.is_backlight_dimmed());
  CHECK(f.backlight_pcts.back() == 50);
  f.advance_ms(display::kDimFadeMs);
  CHECK(f.backlight_pcts.back() == 25);
  f.touch_idle_ms = 0;
  f.service.refresh_backlight();
  CHECK(f.backlight_pcts.back() == 50);
}

TEST_CASE("screen service goes dark with the light at night, wakes low for a touch and full for an alert") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 255);
  report_light(f, 0);
  CHECK_FALSE(f.service.is_backlight_on());  // dark at once, no fade
  CHECK(f.service.get_relative_now().is_kept_off);
  f.touch_idle_ms = 0;
  f.service.start_wake();
  CHECK(f.backlight_pcts.back() == 10);  // the screen floor
  f.clock.uptime_ms += 30'000;
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
  f.service.start_alert_wake(display::kWakeWindowMs);
  CHECK(f.backlight_pcts.back() == 75);
  f.clock.uptime_ms += 1'000;
  f.touch_idle_ms = 0;  // answered: the light's level again
  f.service.refresh_backlight();
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 10);
}

TEST_CASE("light off within 30 s of a touch keeps the wake window") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 255);
  finish_fade(f);
  f.touch();  // someone is using the screen
  f.idle_ms(10'000);
  report_light(f, 0);  // and turns the light off
  CHECK(f.service.is_backlight_on());  // not black under the finger: 20 s of the wake window left
  f.idle_ms(19'900);
  CHECK(f.service.is_backlight_on());
  f.idle_ms(200);
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("screen service leaves the screen on when the light goes off by day or just after a touch") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 255);
  report_sun(f, "above_horizon");
  report_light(f, 0);
  CHECK(f.backlight_pcts.back() == 75);
  f.touch_idle_ms = 10'000;
  report_sun(f, "below_horizon");  // sunset, 10 s after a touch
  CHECK(f.service.is_backlight_on());  // 20 s of the wake window left
  f.clock.uptime_ms += 20'000;
  f.touch_idle_ms = 30'000;
  f.service.refresh_backlight();
  CHECK_FALSE(f.service.is_backlight_on());
}

TEST_CASE("sun unknown counts as day") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 75);
  f.clock.uptime_ms = 1'000'000;
  f.touch_idle_ms = 100'000;
  f.service.start();
  f.service.set_watched(kOfficeLight);  // sun.sun has not reported
  report_light(f, 255);
  report_light(f, 0);
  CHECK(f.service.is_backlight_on());
  CHECK(f.backlight_pcts.back() == 75);
  report_sun(f, "below_horizon");
  CHECK_FALSE(f.service.is_backlight_on());
  report_sun(f, "unavailable");  // any state but below_horizon: day
  CHECK(f.service.is_backlight_on());
  finish_fade(f);  // the light gave it: the follow fade
  CHECK(f.backlight_pcts.back() == 75);
}

TEST_CASE("screen service lights a timed-out screen when the light turns on, and keeps its level when it is lost") {
  ScreenFixture f;
  start_with_light(f);
  f.service.write_timeout_s(30);
  report_light(f, 0);
  CHECK_FALSE(f.service.is_backlight_on());
  report_light(f, 115);  // an arrival
  CHECK(f.service.is_backlight_on());
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 50);
  report_light_state(f, "unavailable");
  CHECK(f.backlight_pcts.back() == 50);
  CHECK_FALSE(f.service.get_relative_now().is_light_available);
  REQUIRE(f.service.get_relative_now().light.has_value());
  CHECK(f.service.get_relative_now().light->level_pct == 45);
}

TEST_CASE("a light turned on that is only sent again after a reconnect is no arrival") {
  ScreenFixture f;
  start_with_light(f);
  f.service.write_timeout_s(30);
  report_light(f, 0);
  REQUIRE_FALSE(f.service.is_backlight_on());
  report_light(f, 115, true);  // turned on while Home Assistant was away: its level, but no wake
  CHECK_FALSE(f.service.is_backlight_on());
  CHECK(f.service.get_relative_now().light->level_pct == 45);
  f.touch_idle_ms = 0;
  f.service.start_wake();
  CHECK(f.backlight_pcts.back() == 50);  // the level it gave
}

TEST_CASE("screen service shows a slider's own level while it moves, then the light's again") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 115);
  finish_fade(f);
  f.touch_idle_ms = 0;
  f.service.set_brightness_pct(90);
  CHECK(f.backlight_pcts.back() == 90);
  f.service.write_brightness_pct(90);
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 60);
}

TEST_CASE("kept on follows the light, skipping timeout, sleep and dim") {
  ScreenFixture f;
  (void)f.settings().write_setting(display::kScheduleEnabledSetting, true);
  (void)f.settings().write_setting(display::kScreenTimeoutSetting, 30);
  (void)f.settings().write_setting(display::kAutoDimSetting, 15);
  f.local_minute = 3 * 60;  // the sleep hours
  start_with_light(f);
  report_light(f, 115);
  REQUIRE_FALSE(f.service.is_backlight_on());
  f.idle_ms(10 * 60'000);
  f.service.set_kept_on(true);
  CHECK(f.service.is_backlight_on());
  CHECK(f.backlight_pcts.back() == 50);  // the followed level, not the brightness
  f.idle_ms(10 * 60'000);  // a long rest without a touch
  CHECK(f.backlight_pcts.back() == 50);
  CHECK_FALSE(f.service.is_backlight_dimmed());
  report_light(f, 0);  // the light off at night: the screen floor, never off while kept on
  f.advance_ms(display::kFollowFadeMs);
  CHECK(f.backlight_pcts.back() == 10);
  CHECK(f.service.is_backlight_on());
}

TEST_CASE("screen service keeps the light's last level while Home Assistant is away") {
  ScreenFixture f;
  start_with_light(f);
  int changed_count = 0;
  f.service.on_relative_light_changed = [&changed_count] { ++changed_count; };
  report_light(f, 115);
  finish_fade(f);
  CHECK(changed_count == 1);
  CHECK(f.service.get_relative_now().is_light_available);
  f.ha.status = home_assistant::HaStatus::unreachable;
  f.advance_ms(1'000);  // the tick reads the status
  CHECK(changed_count == 2);
  CHECK_FALSE(f.service.get_relative_now().is_light_available);
  CHECK(f.backlight_pcts.back() == 50);
  f.ha.status = home_assistant::HaStatus::connecting;
  f.advance_ms(1'000);
  CHECK(f.backlight_pcts.back() == 50);
  f.ha.status = home_assistant::HaStatus::connected;
  f.advance_ms(1'000);
  CHECK(f.service.get_relative_now().is_light_available);
  CHECK(changed_count == 3);
}

TEST_CASE("screen service logged out of Home Assistant gives the brightness, never the light's dark") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 255);
  report_light(f, 0);
  REQUIRE_FALSE(f.service.is_backlight_on());  // kept dark by the light at night
  int changed_count = 0;
  f.service.on_relative_light_changed = [&changed_count] { ++changed_count; };
  f.ha.status = home_assistant::HaStatus::logged_out;
  f.advance_ms(1'000);  // the tick reads the status
  CHECK(f.service.is_backlight_on());
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 75);
  CHECK(changed_count == 1);
  const display::RelativeNow now = f.service.get_relative_now();
  CHECK_FALSE(now.light.has_value());
  CHECK_FALSE(now.is_light_available);
  CHECK_FALSE(now.is_kept_off);
  CHECK(f.is_watched(kLightId));  // the choice is kept
  report_light(f, 0);  // nothing comes while logged out; were it to, it is not taken
  CHECK(f.backlight_pcts.back() == 75);
  f.ha.status = home_assistant::HaStatus::connected;  // logged in again: fresh states
  report_light(f, 115, true);
  report_sun(f, "below_horizon");
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 50);
}

TEST_CASE("set_watched swaps the light's watch, keeps the same light's level and takes a new reference max at once") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 115);
  finish_fade(f);
  REQUIRE(f.backlight_pcts.back() == 50);
  f.service.set_watched({.presence = {}, .light = make_option(kLightId, "Office"), .reference_max_pct = 45});
  CHECK(f.service.get_relative_brightness().strongest_pct == 45);
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 75);  // 45 % is now full
  f.service.set_watched({.presence = {}, .light = make_option("light.kitchen", "Kitchen")});
  CHECK_FALSE(f.is_watched(kLightId));
  CHECK(f.is_watched("light.kitchen"));
  CHECK(f.is_watched(kSunId));
  CHECK_FALSE(f.service.get_relative_now().light.has_value());  // until the new light reports
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 75);
}

TEST_CASE("screen service stores the screen floor and the light-off toggle, and reads them at start") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 115);
  finish_fade(f);
  f.service.write_screen_floor_pct(30);
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 60);  // 30 + 45/70 of the 45 up to 75
  CHECK(f.store.read_string("rel_least").value() == "30");
  f.service.write_light_off_screen_off(false);
  CHECK(f.store.read_string("rel_light_off").value() == "0");
  report_light(f, 0);
  finish_fade(f);
  CHECK(f.service.is_backlight_on());  // the screen floor at night, not off
  CHECK(f.backlight_pcts.back() == 30);
  ScreenFixture g;
  (void)g.settings().write_setting(display::kScreenFloorSetting, 40);
  (void)g.settings().write_setting(display::kLightOffScreenOffSetting, false);
  g.service.start();
  CHECK(g.service.get_relative_brightness().least_pct == 40);
  CHECK(g.service.get_relative_brightness().off_choice == display::LightOffChoice::screen_at_least);
}

TEST_CASE("the reference max slider previews the level the light would give") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 115);
  finish_fade(f);
  f.touch_idle_ms = 0;
  f.service.set_reference_max_preview_pct(45);
  CHECK(f.backlight_pcts.back() == 75);  // at once
  CHECK(f.service.get_relative_brightness().strongest_pct == 70);  // not yet taken
  f.service.set_reference_max_preview_pct(90);
  CHECK(f.backlight_pcts.back() == 45);  // 10 + 45/90 of 65, to the step
  f.idle_ms(display::kPreviewHoldMs + 2'500);  // its release got lost: the next tick, then the follow fade
  CHECK(f.backlight_pcts.back() == 50);
}

TEST_CASE("the screen floor slider previews its own level") {
  ScreenFixture f;
  start_with_light(f);
  report_light(f, 115);
  finish_fade(f);
  f.touch_idle_ms = 0;
  f.service.set_level_preview_pct(30);
  CHECK(f.backlight_pcts.back() == 30);
  f.service.write_screen_floor_pct(30);
  finish_fade(f);
  CHECK(f.backlight_pcts.back() == 60);
}

// GLOSSARY "Alarm stops after" (review minor 3): with the light followed, the rest's alert holds the brightness for
// exactly its length (5 s, 10 s), then the followed level comes back; the session keeps the screen on meanwhile.
TEST_CASE("alert wake for a rest gives the light's level back at its length") {
  for (const int64_t length_ms : {int64_t{5'000}, int64_t{10'000}}) {
    CAPTURE(length_ms);
    ScreenFixture f;
    start_with_light(f);
    report_light(f, 115);  // 45 %: level 50 %
    finish_fade(f);
    REQUIRE(f.service.get_backlight_pct() == 50);
    f.service.set_kept_on(true);
    f.service.start_alert_wake(length_ms);
    CHECK(f.service.get_backlight_pct() == 75);  // the brightness
    f.idle_ms(length_ms - 1'000);
    CHECK(f.service.get_backlight_pct() == 75);
    f.idle_ms(2'000);
    CHECK(f.service.get_backlight_pct() == 50);  // the light's level again
  }
}
