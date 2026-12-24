#include "settings/ui/wifi_view.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using settings::ui::make_wifi_view;
using settings::ui::WifiInput;
using settings::ui::WifiView;

namespace {

std::vector<std::string> names(const WifiView& view) {
  std::vector<std::string> out;
  for (const auto& row : view.saved) out.push_back(row.name);
  return out;
}

}  // namespace

TEST_CASE("the Wi-Fi view lists the joined network apart from the other saved ones") {
  const WifiView view = make_wifi_view({.joined = "Hemma", .saved = {"Hemma", "Grannen", "Stugan"}});
  CHECK(view.title == "Wi-Fi");
  CHECK(view.joined_label == "Joined");
  CHECK(view.joined == "Hemma");
  CHECK(view.saved_label == "Saved");
  CHECK(names(view) == std::vector<std::string>{"Grannen", "Stugan"});
  CHECK(view.join_another == "Join another network");
  CHECK(view.forget_question == "Forget Hemma?");
  CHECK(view.forget == "Forget");
  CHECK(view.notice.empty());
}

TEST_CASE("with no link every saved network is under Saved, and the joining one says so") {
  const WifiView view = make_wifi_view({.saved = {"Hemma", "Grannen"}, .joining = "Grannen"});
  CHECK(view.joined.empty());
  CHECK(view.forget_question.empty());
  CHECK(names(view) == std::vector<std::string>{"Hemma", "Grannen"});
  CHECK_FALSE(view.saved[0].is_joining);
  CHECK(view.saved[1].is_joining);
  CHECK(view.joining_word == "Joining\u2026");
}

TEST_CASE("a failure's words are the notice") {
  const WifiView view = make_wifi_view({.error = copy::CopyId::save_failed});
  CHECK(view.notice == "Not saved. Try again");
}
