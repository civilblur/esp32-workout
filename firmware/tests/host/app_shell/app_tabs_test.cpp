#include <doctest/doctest.h>

#include "app_shell/model/app_tabs.h"
#include "copy/copy.h"

TEST_CASE("the app has five tabs in order: home, routines, stats, music, settings") {
  const auto tabs = app_shell::get_app_tabs();
  REQUIRE(tabs.size() == 5);
  const app_shell::AppTab want[] = {app_shell::AppTab::home, app_shell::AppTab::routines, app_shell::AppTab::stats,
                                    app_shell::AppTab::music, app_shell::AppTab::settings};
  for (size_t index = 0; index < tabs.size(); ++index) CHECK(tabs[index].tab == want[index]);
}

TEST_CASE("each tab is named by its copy row, in English") {
  const char* const want[] = {"HOME", "ROUTINES", "STATS", "MUSIC", "SETTINGS"};
  const auto tabs = app_shell::get_app_tabs();
  REQUIRE(tabs.size() == 5);
  for (size_t index = 0; index < tabs.size(); ++index) {
    CHECK(copy::get_copy(tabs[index].label, copy::Language::en) == want[index]);
  }
}
