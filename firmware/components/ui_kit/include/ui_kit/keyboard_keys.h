#pragma once
// The keyboard's pages as pure text (make_keyboard in widgets.h draws them): each page's keys, row by row, and the
// page a key leads to. No LVGL, so the host tests check them (GLOSSARY "Keyboard", REQUIREMENTS C11).
#include <span>
#include <string_view>

namespace ui_kit {

enum class KeyboardMode {
  // The search keyboard: a–ö with å ä ö and no shift (searches ignore case); its "123" and "#+=" pages are the full
  // keyboard's, iOS's as they are (owner 2026-12-12). For the stop and place searches (C11).
  search,
  full,  // shift, a digits page and a symbols page: for Wi-Fi passwords and names
};
enum class KeyboardPage { lower, upper, digits, symbols };

// The keys with a meaning of their own (the rest type their text).
inline constexpr std::string_view kKeyShift = "⇧";
inline constexpr std::string_view kKeyBackspace = "⌫";
inline constexpr std::string_view kKeySpace = " ";
inline constexpr std::string_view kKeyToDigits = "123";
inline constexpr std::string_view kKeyToSymbols = "#+=";
inline constexpr std::string_view kKeyToLetters = "ABC";
// A hidden key that pads a row (any text but "", which ends a map): neither drawn nor pressed.
inline constexpr std::string_view kKeyHidden = "\x01";
// The return key's place: each keyboard puts its own word there.
inline constexpr std::string_view kKeyReturn = "\x02";

// The page a keyboard of this mode shows for page: the search keyboard has no upper page (lower).
KeyboardPage to_shown_page(KeyboardMode mode, KeyboardPage page);

// The shown page's keys as LVGL's button matrix map: "\n" between the rows, "" at the end; kKeyHidden pads a row,
// kKeyReturn is the return key's place. The bottom row is the page key, the space bar and the return key.
std::span<const char* const> get_keyboard_keys(KeyboardMode mode, KeyboardPage page);

// The page after a tap on key on page: a page key opens its page, shift turns the capitals on or off, a key typed on
// the capitals goes back to lower (shift lasts one key, as on iOS; not the space or delete); any other key keeps it.
KeyboardPage get_page_after_key(KeyboardMode mode, KeyboardPage page, std::string_view key);

}  // namespace ui_kit
