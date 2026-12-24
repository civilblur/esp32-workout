// The keyboard's pages as LVGL button matrix maps (keyboard.cpp gives each key its width, in the same order).
#include "ui_kit/keyboard_keys.h"

namespace ui_kit {
namespace {

// The search keyboard's letters: no shift; the page key "123" at the bottom left.
const char* const kSearchLettersMap[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "å", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "ö", "ä", "\n",
    "\x01", "z", "x", "c", "v", "b", "n", "m", "\x01", "⌫", "\n",
    "123", " ", "\x02", ""};
const char* const kLowerMap[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "å", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "ö", "ä", "\n",
    "⇧", "\x01", "z", "x", "c", "v", "b", "n", "m", "\x01", "⌫", "\n",
    "123", " ", "\x02", ""};
const char* const kUpperMap[] = {
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "Å", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "Ö", "Ä", "\n",
    "⇧", "\x01", "Z", "X", "C", "V", "B", "N", "M", "\x01", "⌫", "\n",
    "123", " ", "\x02", ""};
const char* const kDigitsMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "-", "/", ":", ";", "(", ")", "$", "&", "@", "\"", "\n",
    "#+=", "\x01", ".", ",", "?", "!", "'", "\x01", "⌫", "\n",
    "ABC", " ", "\x02", ""};
const char* const kSymbolsMap[] = {
    "[", "]", "{", "}", "#", "%", "^", "*", "+", "=", "\n",
    "_", "\\", "|", "~", "<", ">", "£", "¥", "§", "•", "\n",
    "123", "\x01", ".", ",", "?", "!", "'", "\x01", "⌫", "\n",
    "ABC", " ", "\x02", ""};

}  // namespace

KeyboardPage to_shown_page(KeyboardMode mode, KeyboardPage page) {
  return mode == KeyboardMode::search && page == KeyboardPage::upper ? KeyboardPage::lower : page;
}

std::span<const char* const> get_keyboard_keys(KeyboardMode mode, KeyboardPage page) {
  switch (to_shown_page(mode, page)) {
    case KeyboardPage::lower:
      if (mode == KeyboardMode::search) return kSearchLettersMap;
      return kLowerMap;
    case KeyboardPage::upper: return kUpperMap;
    case KeyboardPage::digits: return kDigitsMap;  // iOS's, on every keyboard (owner 2026-12-12)
    case KeyboardPage::symbols: return kSymbolsMap;
  }
  return kSearchLettersMap;
}

KeyboardPage get_page_after_key(KeyboardMode mode, KeyboardPage page, std::string_view key) {
  KeyboardPage next = page;
  if (key == kKeyShift) {
    next = page == KeyboardPage::upper ? KeyboardPage::lower : KeyboardPage::upper;
  } else if (key == kKeyToDigits) {
    next = KeyboardPage::digits;
  } else if (key == kKeyToSymbols) {
    next = KeyboardPage::symbols;
  } else if (key == kKeyToLetters) {
    next = KeyboardPage::lower;
  } else if (page == KeyboardPage::upper && key != kKeySpace && key != kKeyBackspace) {
    next = KeyboardPage::lower;
  }
  return to_shown_page(mode, next);
}

}  // namespace ui_kit
