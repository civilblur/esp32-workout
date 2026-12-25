#pragma once
// The boot screen's ownership inside the app slice (show_boot_screen is in app/app.h): the one boot screen, from
// show_boot_screen until the app's first screen replaces it.
#include <cstdint>
#include <functional>

#include "lvgl.h"
#include "ui_kit/boot_view.h"

namespace app::ui {

// The boot screen while it is up (nullptr once it is freed or before it shows).
lv_obj_t* get_boot_screen();

// LVGL ticks since show_boot_screen showed it (0 when none was shown).
uint32_t get_boot_screen_age_ms();

// What show_boot_screen was told: the crash count in a row (the safe start's RESTARTS).
int32_t get_boot_crash_count();

// Shows view on the boot screen while it is up; on_retry: START AGAIN's action. Does nothing once it is freed.
void show_boot_view(const ui_kit::BootView& view, std::function<void()> on_retry = {});

// Frees the boot screen once another screen is the active one; does nothing while it still is, or when none is shown.
void release_boot_screen();

}  // namespace app::ui
