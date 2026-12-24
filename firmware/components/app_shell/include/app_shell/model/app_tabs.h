#pragma once
// The app's five tabs, in tab bar order (pure: no LVGL). The frame maps each spec to a ui_kit::TabItem and its glyph.
#include <span>

#include "copy/copy.h"

namespace app_shell {

enum class AppTab { home, routines, stats, music, settings };

struct AppTabSpec {
  AppTab tab;
  copy::CopyId label;
};

// Five specs: home, routines, stats, music, settings.
std::span<const AppTabSpec> get_app_tabs();

}  // namespace app_shell
