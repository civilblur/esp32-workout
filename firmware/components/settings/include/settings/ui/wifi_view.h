#pragma once
// What Settings' Wi-Fi page shows (GLOSSARY "Wi-Fi page"), as plain data: no LVGL. A network's name is the person's own
// text and is kept as given.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "copy/copy.h"

namespace settings::ui {

struct WifiSavedRow {
  std::string name;
  bool is_joining = false;  // "Joining…" at its right
  std::function<void()> on_tap = {};
};

struct WifiView {
  std::string title;
  std::string back;
  std::string joined_label;
  std::string joined;  // the joined network's name; empty: no Joined section
  std::string saved_label;
  std::vector<WifiSavedRow> saved;  // newest first, without the joined one; empty: no Saved section
  std::string joining_word;
  std::string join_another;
  std::string notice;           // under the header, in warn; empty: none
  std::string forget_question;  // empty when nothing is joined
  std::string forget;
  std::function<void()> on_back = {};
  std::function<void()> on_joined_tap = {};
  std::function<void()> on_join_another = {};
};

struct WifiInput {
  std::string joined = {};              // the network the device is on; empty: none
  std::vector<std::string> saved = {};  // every saved network, newest first
  std::string joining = {};             // the saved network tapped, while it joins
  std::optional<copy::CopyId> error = std::nullopt;

  bool operator==(const WifiInput&) const = default;
};

WifiView make_wifi_view(const WifiInput& input);

}  // namespace settings::ui
