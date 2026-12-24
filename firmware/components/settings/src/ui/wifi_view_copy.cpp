// make_wifi_view: the Wi-Fi page's words.
#include <array>
#include <string_view>
#include <utility>

#include "settings/ui/wifi_view.h"

namespace settings::ui {
namespace {

using copy::CopyId;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

WifiView make_wifi_view(const WifiInput& input) {
  WifiView view;
  view.title = get_text(CopyId::setup_wifi_title);
  view.back = get_text(CopyId::back);
  view.joined_label = get_text(CopyId::joined);
  view.joined = input.joined;
  view.saved_label = get_text(CopyId::saved_networks);
  for (const std::string& name : input.saved) {
    if (name != input.joined) view.saved.push_back({.name = name, .is_joining = name == input.joining});
  }
  view.joining_word = get_text(CopyId::wifi_joining);
  view.join_another = get_text(CopyId::join_another);
  if (input.error) view.notice = get_text(*input.error);
  if (!input.joined.empty()) {
    const std::array<std::string_view, 1> values{input.joined};
    view.forget_question = copy::format_copy(CopyId::forget_named, copy::Language::en, values);
  }
  view.forget = get_text(CopyId::forget);
  return view;
}

}  // namespace settings::ui
