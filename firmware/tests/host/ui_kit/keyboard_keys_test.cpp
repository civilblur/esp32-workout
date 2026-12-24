#include <algorithm>
#include <string_view>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/keyboard_keys.h"

using ui_kit::get_keyboard_keys;
using ui_kit::get_page_after_key;
using ui_kit::KeyboardMode;
using ui_kit::KeyboardPage;

namespace {

using Rows = std::vector<std::vector<std::string_view>>;

// The page's keys row by row, as the keyboard shows them: no hidden keys.
Rows get_rows(KeyboardMode mode, KeyboardPage page) {
  Rows rows(1);
  for (const char* key : get_keyboard_keys(mode, page)) {
    const std::string_view text = key;
    if (text.empty()) break;
    if (text == "\n") {
      rows.emplace_back();
    } else if (text != ui_kit::kKeyHidden) {
      rows.back().push_back(text);
    }
  }
  return rows;
}

bool has_key(const Rows& rows, std::string_view key) {
  return std::ranges::any_of(rows, [key](const auto& row) { return std::ranges::find(row, key) != row.end(); });
}

}  // namespace

TEST_CASE("abc_returns_to_letters") {
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::digits, "ABC") == KeyboardPage::lower);
  CHECK(get_rows(KeyboardMode::full, KeyboardPage::lower)[0].front() == "q");
}

TEST_CASE("full_keyboard_pages_unchanged") {
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::lower, ui_kit::kKeyShift) == KeyboardPage::upper);
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::upper, "A") == KeyboardPage::lower);  // shift: one key
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::upper, " ") == KeyboardPage::upper);
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::lower, "123") == KeyboardPage::digits);
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::digits, "#+=") == KeyboardPage::symbols);
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::symbols, "123") == KeyboardPage::digits);
  CHECK(get_page_after_key(KeyboardMode::full, KeyboardPage::symbols, "ABC") == KeyboardPage::lower);
  const Rows digits = get_rows(KeyboardMode::full, KeyboardPage::digits);
  CHECK(digits[2].front() == "#+=");
  CHECK(has_key(digits, "@"));
  CHECK(get_rows(KeyboardMode::full, KeyboardPage::lower)[2].front() == ui_kit::kKeyShift);
}
