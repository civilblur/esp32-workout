#pragma once
// First-run setup's Wi-Fi screens (REQUIREMENTS H4: Wi-Fi, then the app). Plain views with the text already made, and
// one open_<screen> per screen that builds and loads it. Every screen has a nav bar (except the keyboard screen's own)
// and one obvious thing to do.
//
// A Wi-Fi network's name is the person's own text and is shown as given; every other word comes from the copy table.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "copy/copy.h"
#include "copy/language.h"
#include "ui_kit/bilingual_text.h"
#include "ui_kit/widgets.h"

namespace setup {

// ---- wifi_list (H4, F4) ----

struct WifiNetwork {
  std::string name;         // as the network calls itself
  int32_t signal_bars = 3;  // 1..3
  bool is_locked = true;    // needs a password
};

struct WifiListView {
  copy::LanguageMode language;
  std::vector<WifiNetwork> networks;  // strongest first
  bool is_scanning = false;           // a small spinner after the header while looking
  bool is_empty_scan = false;         // the scan has heard nothing so far: "No networks found" under the header
                                      // (is_scanning keeps its spinner)
  // A saved network is joining at start (no row to mark): the header's spinner shows.
  bool is_joining = false;
  // The row of the open network tapped, while it joins.
  std::optional<size_t> joining_row = std::nullopt;
};
// on_not_listed: the "Don't see your network?" row (opens wifi_unusable for a 5 GHz network).
void open_wifi_list(const WifiListView& view, std::function<void()> on_back, std::function<void(size_t)> on_choose,
                    std::function<void()> on_not_listed);

// ---- wifi_password (F4: full keyboard, show password) ----

struct WifiPasswordView {
  copy::LanguageMode language;
  std::string network_name;
  std::string typed;
  bool is_shown = false;  // the password as text instead of dots
  ui_kit::KeyboardPage page = ui_kit::KeyboardPage::lower;
  bool is_joining = false;  // "Join" is "Joining…" with a spinner, the keys ignored, until the network answers;
                            // the error is not shown then
  // What went wrong with the last try, under the field: wifi_wrong_password or wifi_couldnt_join. None: nothing.
  std::optional<copy::CopyId> error = std::nullopt;
  // Whether a typed password is one the return key ("Join") may send: the controller passes a WPA length rule.
  std::function<bool(std::string_view)> is_password_ready = {};
};
// on_join gets the password as typed ("Join", the button or the keyboard's return key: both dimmed and inert until
// is_password_ready says yes); on_show whether the text is shown now; on_typed the whole password after each key.
void open_wifi_password(const WifiPasswordView& view, std::function<void()> on_back,
                        std::function<void(const std::string& password)> on_join,
                        std::function<void(bool)> on_show = {}, std::function<void(const std::string&)> on_typed = {});

// ---- wifi_unusable (F4: a network the board can't use, said plainly) ----

enum class WifiProblem {
  only_5ghz,               // not in the list at all: the board only hears 2.4 GHz
  cant_join,               // a join that ended in a wrong password, no answer or no time left
};

struct WifiUnusableView {
  copy::LanguageMode language;
  WifiProblem problem = WifiProblem::only_5ghz;
  std::string network_name;  // cant_join: the network tapped
};
// on_try_again: the page's button; empty for the 5 GHz page (it has no join to repeat).
void open_wifi_unusable(const WifiUnusableView& view, std::function<void()> on_back,
                        std::function<void()> on_try_again);

}  // namespace setup
