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

TEST_CASE("search_keyboard_has_page_key") {
  const Rows rows = get_rows(KeyboardMode::search, KeyboardPage::lower);
  REQUIRE(rows.size() == 4);
  // The bottom row as on every keyboard: the page key, the space bar, the return key.
  CHECK(rows[3] == std::vector<std::string_view>{"123", " ", ui_kit::kKeyReturn});
  CHECK(has_key(rows, "å"));
  CHECK(has_key(rows, "ä"));
  CHECK(has_key(rows, "ö"));
  CHECK(has_key(rows, ui_kit::kKeyBackspace));
  CHECK_FALSE(has_key(rows, ui_kit::kKeyShift));  // searches ignore case
}

TEST_CASE("search_digits_page_types_digits") {
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::lower, "123") == KeyboardPage::digits);
  const Rows rows = get_rows(KeyboardMode::search, KeyboardPage::digits);
  REQUIRE(rows.size() == 4);
  CHECK(rows[0] == std::vector<std::string_view>{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"});
  CHECK(has_key(rows, ui_kit::kKeyBackspace));
  CHECK(rows[3] == std::vector<std::string_view>{"ABC", " ", ui_kit::kKeyReturn});
  CHECK_FALSE(has_key(rows, ui_kit::kKeyShift));
  // A typed digit keeps the page, so "509" is three taps.
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::digits, "5") == KeyboardPage::digits);
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::digits, ui_kit::kKeyBackspace) ==
        KeyboardPage::digits);
}

// The search keyboard's number pages are iOS's, as the full keyboard has them (owner 2026-12-12): only shift is left
// out.
TEST_CASE("search_keyboard_digits_equal_full") {
  CHECK(get_rows(KeyboardMode::search, KeyboardPage::digits) == get_rows(KeyboardMode::full, KeyboardPage::digits));
  CHECK(get_rows(KeyboardMode::search, KeyboardPage::symbols) == get_rows(KeyboardMode::full, KeyboardPage::symbols));
}

TEST_CASE("search_keyboard_has_symbols_page") {
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::digits, "#+=") == KeyboardPage::symbols);
  const Rows rows = get_rows(KeyboardMode::search, KeyboardPage::symbols);
  REQUIRE(rows.size() == 4);
  CHECK(rows[2].front() == "123");
  CHECK(has_key(rows, "#"));
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::symbols, "123") == KeyboardPage::digits);
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::symbols, "ABC") == KeyboardPage::lower);
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::symbols, "%") == KeyboardPage::symbols);
}

TEST_CASE("abc_returns_to_letters") {
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::digits, "ABC") == KeyboardPage::lower);
  CHECK(get_rows(KeyboardMode::search, KeyboardPage::lower)[0].front() == "q");
}

TEST_CASE("search_keyboard_has_no_shift") {
  using ui_kit::to_shown_page;
  CHECK(to_shown_page(KeyboardMode::search, KeyboardPage::upper) == KeyboardPage::lower);
  CHECK(to_shown_page(KeyboardMode::search, KeyboardPage::symbols) == KeyboardPage::symbols);
  CHECK(to_shown_page(KeyboardMode::search, KeyboardPage::digits) == KeyboardPage::digits);
  CHECK(to_shown_page(KeyboardMode::full, KeyboardPage::upper) == KeyboardPage::upper);
  CHECK(get_page_after_key(KeyboardMode::search, KeyboardPage::lower, ui_kit::kKeyShift) == KeyboardPage::lower);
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
