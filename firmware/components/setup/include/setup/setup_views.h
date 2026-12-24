#pragma once
// First-run setup's Wi-Fi screens (REQUIREMENTS H4: Wi-Fi, then the app). Plain views with the text already made, and
// one open_<screen> per screen that builds and loads it. Every screen is a ui_kit::make_page (empty status bar, header,
// column) and has one obvious thing to do.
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
  bool is_scanning = false;           // a small spinner at the right of "Choose your network" while looking
  bool is_empty_scan = false;         // the scan has heard nothing so far: "No networks found" where the list would
                                      // be (is_scanning keeps its spinner)
  // A saved network is joining at start (no row to mark): the same spinner shows.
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
  bool is_joining = false;  // "Joining…" under the field and the keyboard disabled, until the network answers; the
                            // error is not shown then
  // What went wrong with the last try, under the field, the field outlined in warn: wifi_wrong_password. None: nothing.
  std::optional<copy::CopyId> error = std::nullopt;
  // Whether a typed password is one the return key ("Join") may send: the controller passes a WPA length rule.
  std::function<bool(std::string_view)> is_password_ready = {};
};
// on_join gets the password as typed (the keyboard's return key "Join", the only join: disabled until
// is_password_ready says yes); on_show whether the text is shown now; on_typed the whole password after each key.
void open_wifi_password(const WifiPasswordView& view, std::function<void()> on_back,
                        std::function<void(const std::string& password)> on_join,
                        std::function<void(bool)> on_show = {}, std::function<void(const std::string&)> on_typed = {});

// ---- wifi_unusable (F4: a network the board can't use, said plainly) ----

enum class WifiProblem {
  only_5ghz,               // not in the list at all: the board only hears 2.4 GHz
  cant_join,               // a join that failed or ran out of time, or an open network that refused (a typed password
                           // the router refuses goes back to wifi_password instead)
};

struct WifiUnusableView {
  copy::LanguageMode language;
  WifiProblem problem = WifiProblem::only_5ghz;
  std::string network_name;  // cant_join: the network tapped
};
// on_try_again: the page's button, TRY AGAIN; empty for the 5 GHz page (it has no join to repeat).
void open_wifi_unusable(const WifiUnusableView& view, std::function<void()> on_back,
                        std::function<void()> on_try_again);

}  // namespace setup
