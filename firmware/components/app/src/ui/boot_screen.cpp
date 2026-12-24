// show_boot_screen and release_boot_screen: the screen between the panel coming up and the app's first screen.
#include "boot_screen.h"

#include "app/app.h"
#include "lvgl.h"
#include "ui_kit/ui/boot_screen.h"

namespace app {
namespace {

lv_obj_t* boot_screen = nullptr;

}  // namespace

lv_obj_t* show_boot_screen() {
  boot_screen = ui_kit::make_boot_screen(nullptr);  // loads it
  return boot_screen;
}

namespace ui {

void release_boot_screen() {
  if (boot_screen == nullptr || lv_screen_active() == boot_screen) return;
  lv_obj_delete(boot_screen);
  boot_screen = nullptr;
}

}  // namespace ui
}  // namespace app
