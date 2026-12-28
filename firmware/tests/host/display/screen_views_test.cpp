// The texts of Settings → SCREEN and its pages (display/ui/screen_views.h) and the Presence sensor page
// (display/ui/presence_views.h): every word from the copy table.
#include "display/ui/screen_views.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "display/screen_test_support.h"
#include "display/ui/presence_views.h"
#include "home_assistant/model/entity_domains.h"

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"

namespace {

struct ViewsFixture {
  FakeHaConnection ha;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  std::optional<int32_t> local_minute = 12 * 60;
  display::ScreenService screen{ha,
                                store,
                                clock,
                                scheduler,
                                [](float) {},
                                [] { return int64_t{0}; },
                                [this] { return local_minute.has_value(); },
                                [this] { return local_minute.value_or(0); }};
  ViewsFixture() { screen.start(); }
};

}  // namespace

TEST_CASE("screen texts: percent, timeout, auto-dim and dim by") {
  using namespace display::ui;
  CHECK(make_percent_text(75) == "75 %");
  CHECK(make_timeout_text(30) == "30 s");
  CHECK(make_timeout_text(60) == "60 s");
  CHECK(make_timeout_text(300) == "5 min");
  CHECK(make_timeout_text(3600) == "60 min");
  CHECK(make_timeout_text(7200) == "120 min");
  CHECK(make_timeout_text(0) == "Never");
  CHECK(make_timeout_text(42) == "Never");
  CHECK(make_auto_dim_text(0) == "Never");
  CHECK(make_auto_dim_text(15) == "15 s");
  CHECK(make_auto_dim_text(600) == "10 min");
  CHECK(make_dim_by_text(50) == "50 %");
  CHECK(make_dim_by_text(0) == "Lowest");
  CHECK(make_dim_by_text(40) == "Lowest");  // not an option: the default
}

TEST_CASE("the Sleep row says the hours, or Off without sleep hours") {
  using display::ui::make_sleep_row_text;
  CHECK(make_sleep_row_text({true, 23 * 60, 6 * 60 + 30}) == "23:00–06:30");
  CHECK(make_sleep_row_text({false, 23 * 60, 7 * 60}) == "Off");
  CHECK(make_sleep_row_text({true, 8 * 60, 8 * 60}) == "Off");
}

TEST_CASE("SCREEN's rows: the values, the stepper's ends and the auto-dim notice") {
  ViewsFixture f;
  CHECK(display::ui::make_brightness_row_text(f.screen) == "100 %");
  f.screen.write_brightness_pct(75);
  f.screen.write_timeout_s(30);
  display::ui::ScreenRows rows = display::ui::make_screen_rows(f.screen);
  CHECK(rows.brightness == "75 %");
  CHECK(rows.timeout == "30 s");
  CHECK_FALSE(rows.can_shorten_timeout);
  CHECK(rows.can_lengthen_timeout);
  CHECK(rows.auto_dim == "Never");
  CHECK(rows.sleep == "Off");
  CHECK(rows.notice.empty());
  f.screen.write_auto_dim_s(60);  // dims after 60 s, off after 30 s
  rows = display::ui::make_screen_rows(f.screen);
  CHECK(rows.auto_dim == "60 s");
  CHECK(rows.notice == "The screen turns off before it would dim.");
  f.screen.write_timeout_s(0);
  rows = display::ui::make_screen_rows(f.screen);
  CHECK(rows.timeout == "Never");
  CHECK_FALSE(rows.can_lengthen_timeout);
  CHECK(rows.notice.empty());
}

TEST_CASE("SCREEN's rows: Screen rotation's four segments and the stored one selected") {
  ViewsFixture f;
  CHECK(display::ui::make_rotation_text(270) == "270°");
  CHECK(display::ui::make_rotation_text(45) == "0°");
  display::ui::ScreenRows rows = display::ui::make_screen_rows(f.screen);
  CHECK(rows.rotations == std::vector<std::string>{"0°", "90°", "180°", "270°"});
  CHECK(rows.rotation_index == 0);
  f.screen.write_rotation_deg(180);
  rows = display::ui::make_screen_rows(f.screen);
  CHECK(rows.rotation_index == 2);
}

TEST_CASE("the Brightness page: LEVEL, the stored level, the slider's range") {
  ViewsFixture f;
  f.screen.write_brightness_pct(75);
  const display::ui::BrightnessView view = display::ui::make_brightness_view(f.screen, {});
  CHECK(view.title == "Brightness");
  CHECK(view.level_label == "Level");
  CHECK(view.level_pct == 75);
  CHECK(view.unit == "%");
  CHECK(view.min_pct == 10);
  CHECK(view.max_pct == 100);
  CHECK(view.min_text == "10");
  CHECK(view.max_text == "100");
  CHECK(display::ui::make_level_text(73) == "75");
}

TEST_CASE("the Auto-dim page says what the screen will do") {
  ViewsFixture f;
  f.screen.write_brightness_pct(75);
  f.screen.write_auto_dim_s(30);
  f.screen.write_dim_by_pct(50);
  display::ui::AutoDimView view = display::ui::make_auto_dim_view(f.screen);
  CHECK(view.title == "Auto-dim");
  CHECK(view.after.label == "Dim after");
  CHECK(view.after.value == "30 s");
  CHECK(view.after.can_less);
  CHECK(view.after.can_more);
  CHECK(view.by.label == "Dim by");
  CHECK(view.by.value == "50 %");
  CHECK(view.by.is_enabled);
  CHECK(view.sleep_hours_only_label == "Sleep hours only");
  CHECK(view.note.text == "Fades to 35 % over a minute.");  // 75 % less half, down to a step
  CHECK_FALSE(view.note.is_warn);

  f.screen.write_timeout_s(30);  // off as it would dim
  view = display::ui::make_auto_dim_view(f.screen);
  CHECK(view.note.text == "The screen turns off before it would dim.");
  CHECK(view.note.is_warn);

  f.screen.write_timeout_s(0);
  f.screen.write_dim_in_sleep_hours_only(true);  // the sleep schedule is off
  view = display::ui::make_auto_dim_view(f.screen);
  CHECK(view.note.text == "Sleep is off, so the screen never dims.");
  CHECK(view.note.is_warn);

  f.screen.write_auto_dim_s(0);
  view = display::ui::make_auto_dim_view(f.screen);
  CHECK(view.after.value == "Never");
  CHECK(view.after.can_less);
  CHECK_FALSE(view.after.can_more);
  CHECK_FALSE(view.by.is_enabled);
  CHECK_FALSE(view.is_sleep_hours_only_enabled);
  CHECK(view.note.text == "The screen never dims.");
  CHECK_FALSE(view.note.is_warn);
}

TEST_CASE("the Auto-dim page's lowest level and DIM BY's ends") {
  ViewsFixture f;
  f.screen.write_auto_dim_s(15);
  display::ui::AutoDimView view = display::ui::make_auto_dim_view(f.screen);
  CHECK(view.by.value == "Lowest");
  CHECK_FALSE(view.by.can_more);  // Lowest dims the most
  CHECK(view.by.can_less);
  CHECK(view.note.text == "Fades to 5 % over a minute.");
  f.screen.write_dim_by_pct(25);
  view = display::ui::make_auto_dim_view(f.screen);
  CHECK_FALSE(view.by.can_less);
}

TEST_CASE("the Sleep page: the switch, the two times and its line") {
  ViewsFixture f;
  display::ui::SleepView view = display::ui::make_sleep_view(f.screen);
  CHECK(view.title == "Sleep");
  CHECK(view.switch_label == "Sleep schedule");
  CHECK_FALSE(view.is_on);
  CHECK(view.off_label == "Off from");
  CHECK(view.to_label == "To");
  CHECK(view.off_minute == 23 * 60);
  CHECK(view.on_minute == 7 * 60);
  CHECK(view.note.text.empty());  // off: nothing to say

  f.screen.write_schedule({true, 23 * 60, 7 * 60});
  view = display::ui::make_sleep_view(f.screen);
  CHECK(view.is_on);
  CHECK(view.note.text == "A tap lights the screen for 30 s.");
  CHECK_FALSE(view.note.is_warn);

  f.screen.write_schedule({true, 7 * 60, 7 * 60});
  view = display::ui::make_sleep_view(f.screen);
  CHECK(view.note.text == "Off from and to are the same, so the screen stays on.");
  CHECK(view.note.is_warn);

  f.local_minute.reset();
  f.screen.write_schedule({true, 23 * 60, 7 * 60});
  view = display::ui::make_sleep_view(f.screen);
  CHECK(view.note.text == "The schedule starts once the clock is set.");
  CHECK(view.note.is_warn);
}

// ---- Presence sensor (WakeOnPresence.dc.html, Settings.dc.html, Sleep.dc.html) ----

namespace {

using screen_test::kSensorId;
using screen_test::make_option;
using screen_test::report_presence;
using screen_test::ScreenFixture;

const display::HaChoices kOffice{.presence = make_option(kSensorId, "Office presence"), .light = {}};

std::vector<std::string> to_texts(const std::vector<display::ui::ScreenNote>& notes) {
  std::vector<std::string> texts;
  for (const display::ui::ScreenNote& note : notes) texts.push_back((note.is_warn ? "! " : "") + note.text);
  return texts;
}

constexpr const char* kWakes = "The screen wakes when someone comes in.";

}  // namespace

TEST_CASE("the Presence sensor row: Off without a sensor, the sensor's name with one") {
  CHECK(display::ui::make_presence_sensor_row_text({}) == "Off");
  CHECK(display::ui::make_presence_sensor_row_text(kOffice) == "Office presence");
}

TEST_CASE("the presence sensor picker: presence binary sensors with their states, None pinned") {
  const home_assistant::PickerSpec spec = display::ui::make_presence_sensor_picker_spec();
  CHECK(spec.title == "Presence sensor");
  REQUIRE(spec.domains.size() == home_assistant::kPresenceDomains.size());
  CHECK(spec.domains[0] == "binary_sensor");
  CHECK(spec.pinned_label == "None");
  CHECK(spec.shows_states);
  CHECK_FALSE(spec.has_player_state_filter);
  REQUIRE(spec.keep);
  home_assistant::EntityOption motion = make_option("binary_sensor.hallway_motion", "Hallway motion");
  motion.device_class = "motion";
  home_assistant::EntityOption door = make_option("binary_sensor.front_door", "Front door");
  door.device_class = "door";
  CHECK(spec.keep(motion));
  CHECK_FALSE(spec.keep(door));
  REQUIRE(spec.to_state_text);  // the page's words for on / off, the picker's own for the rest
  CHECK(spec.to_state_text("on") == "Someone there");
  CHECK(spec.to_state_text("off") == "No one there");
  CHECK(spec.to_state_text("unavailable") == "Unavailable");
  CHECK(spec.to_state_text("unknown") == "Unknown");
}

TEST_CASE("the Sleep page's Stay on while someone is there: hidden without a sensor, shown with one") {
  ScreenFixture f;
  f.service.start();
  display::ui::SleepView view = display::ui::make_sleep_view(f.service);
  CHECK_FALSE(view.has_stay_on);
  f.service.set_watched(kOffice);
  view = display::ui::make_sleep_view(f.service);
  CHECK(view.has_stay_on);
  CHECK(view.stay_on_label == "Stay on while someone is there");
  CHECK_FALSE(view.is_stay_on);
  f.service.write_schedule({true, 23 * 60, 7 * 60, true});
  view = display::ui::make_sleep_view(f.service);
  CHECK(view.is_stay_on);
  f.service.write_schedule({false, 23 * 60, 7 * 60, true});  // the schedule off: still shown, still set
  view = display::ui::make_sleep_view(f.service);
  CHECK(view.has_stay_on);
  CHECK(view.is_stay_on);
  f.ha.status = home_assistant::HaStatus::logged_out;  // logged out: the sensor is kept, so is its switch
  view = display::ui::make_sleep_view(f.service);
  CHECK(view.has_stay_on);
}

TEST_CASE("the Presence sensor page without a sensor: None and one line") {
  ScreenFixture f;
  f.service.start();
  const display::ui::PresenceSensorView view = display::ui::make_presence_sensor_view(f.service, {});
  CHECK(view.title == "Presence sensor");
  CHECK(view.sensor_label == "Presence sensor");
  CHECK(view.sensor_name == "None");
  CHECK(view.state_text.empty());
  CHECK(to_texts(view.notes) == std::vector<std::string>{"Pick a sensor to wake the screen when someone comes in."});
}

TEST_CASE("the Presence sensor page: someone there, no one there, the sleep and timeout lines") {
  ScreenFixture f;
  f.service.start();
  f.service.set_watched(kOffice);
  f.service.write_timeout_s(600);
  report_presence(f, "on");
  display::ui::PresenceSensorView view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.sensor_name == "Office presence");
  CHECK(view.state_text == "Someone there");
  CHECK_FALSE(view.is_state_dim);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{kWakes, "It turns off after 10 min with no one there, even during a session."});

  f.service.write_schedule({true, 23 * 60, 7 * 60});  // sleep hours, STAY ON off: the arrival doesn't wake in them
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{kWakes, "Not in sleep hours (23:00–07:00).",
                                 "It turns off after 10 min with no one there, even during a session."});
  f.service.write_schedule({true, 23 * 60, 7 * 60, true});  // STAY ON: no sleep line
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.notes.size() == 2);

  report_presence(f, "off");
  f.service.write_timeout_s(0);  // Never: a vacant room still turns it off, after 30 s
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.state_text == "No one there");
  CHECK_FALSE(view.is_state_dim);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{kWakes, "It turns off after 30 s with no one there, even during a session."});
}

TEST_CASE("the Presence sensor page: Unknown while the sensor is unavailable or Home Assistant away") {
  ScreenFixture f;
  f.service.start();
  f.service.set_watched(kOffice);
  f.service.write_schedule({true, 23 * 60, 7 * 60});
  display::ui::PresenceSensorView view = display::ui::make_presence_sensor_view(f.service, kOffice);
  // Unknown: only why, and that the screen works as without a sensor (no wake or sleep lines: they don't apply now).
  CHECK(view.state_text == "Unknown");  // no state yet: nothing to warn about
  CHECK(view.is_state_dim);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{"Loading…", "Until then the screen works as without a sensor."});

  report_presence(f, "on");
  report_presence(f, "unavailable");
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.state_text == "Unknown");
  CHECK(view.is_state_dim);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{"! Sensor unavailable", "Until it's back the screen works as without a sensor."});

  report_presence(f, "on");
  f.ha.status = home_assistant::HaStatus::unreachable;  // as the page reads it now (the service's tick may lag)
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.state_text == "Unknown");
  CHECK(view.is_state_dim);
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{"! Can't reach Home Assistant", "Until then the screen works as without a sensor."});

  f.ha.status = home_assistant::HaStatus::connecting;  // on its way back: unknown, not a warning
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.state_text == "Unknown");
  CHECK(to_texts(view.notes) ==
        std::vector<std::string>{"Connecting", "Until then the screen works as without a sensor."});

  f.ha.status = home_assistant::HaStatus::connected;
  f.advance_ms(1'000);  // the service reads the status on its tick: the sensor's last state counts again
  view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.state_text == "Someone there");
}

TEST_CASE("the Presence sensor page logged out: the name kept, log in first") {
  ScreenFixture f;
  f.service.start();
  f.service.set_watched(kOffice);
  report_presence(f, "on");
  f.ha.status = home_assistant::HaStatus::logged_out;
  display::ui::PresenceSensorView view = display::ui::make_presence_sensor_view(f.service, kOffice);
  CHECK(view.sensor_name == "Office presence");
  CHECK(view.state_text.empty());
  CHECK(to_texts(view.notes) == std::vector<std::string>{"! Log in to Home Assistant first",
                                                         "Until then the screen works as without a sensor."});
  view = display::ui::make_presence_sensor_view(f.service, {});  // no sensor: nothing works as without one
  CHECK(view.sensor_name == "None");
  CHECK(to_texts(view.notes) == std::vector<std::string>{"! Log in to Home Assistant first"});
}
