// The texts of Settings → SCREEN and its pages (display/ui/screen_views.h): every word from the copy table.
#include "display/ui/screen_views.h"

#include <doctest/doctest.h>

#include <optional>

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
