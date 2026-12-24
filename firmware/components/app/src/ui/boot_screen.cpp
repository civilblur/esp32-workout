// show_boot_screen and the boot screen's ownership: the screen between the panel coming up and the app's first screen.
#include "boot_screen.h"

#include <utility>

#include "app/app.h"
#include "app/model/boot_sequence.h"
#include "app/ui/boot_view_copy.h"
#include "ui_kit/ui/boot_screen.h"

namespace app {
namespace {

lv_obj_t* boot_screen = nullptr;
uint32_t shown_tick = 0;
int32_t crash_count = 0;

}  // namespace

lv_obj_t* show_boot_screen(const BootStart& start) {
  crash_count = start.crashes_in_a_row;
  // At the panel's start the uptime is not the app's yet: the state's times are relative to now (0).
  ui::BootFacts facts;
  facts.crashes_in_a_row = start.crashes_in_a_row;
  const ui_kit::BootView view = ui::make_boot_view(make_boot_state(start.is_safe_start, 0), facts);
  lv_obj_t* earlier = boot_screen;  // a boot screen still up from an earlier start (the simulator's next scenario)
  boot_screen = ui_kit::make_boot_screen(view);  // loads it
  if (earlier != nullptr) lv_obj_delete(earlier);
  shown_tick = lv_tick_get();
  return boot_screen;
}

namespace ui {

lv_obj_t* get_boot_screen() { return boot_screen; }

uint32_t get_boot_screen_age_ms() { return boot_screen != nullptr ? lv_tick_elaps(shown_tick) : 0; }

int32_t get_boot_crash_count() { return crash_count; }

void show_boot_view(const ui_kit::BootView& view, std::function<void()> on_retry) {
  if (boot_screen != nullptr) ui_kit::update_boot_screen(boot_screen, view, std::move(on_retry));
}

void release_boot_screen() {
  if (boot_screen == nullptr || lv_screen_active() == boot_screen) return;
  lv_obj_delete(boot_screen);  // its timers and animations with it
  boot_screen = nullptr;
}

}  // namespace ui
}  // namespace app
