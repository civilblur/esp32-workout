#include "app_shell/model/app_tabs.h"

#include <array>

namespace app_shell {

std::span<const AppTabSpec> get_app_tabs() {
  static constexpr std::array<AppTabSpec, 5> kTabs{{
      {AppTab::home, copy::CopyId::tab_home},
      {AppTab::routines, copy::CopyId::tab_routines},
      {AppTab::stats, copy::CopyId::tab_stats},
      {AppTab::music, copy::CopyId::tab_music},
      {AppTab::settings, copy::CopyId::tab_settings},
  }};
  return kTabs;
}

}  // namespace app_shell
