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

TEST_CASE("full_keyboard_layout_is_the_mockups") {
  const Rows lower = get_rows(KeyboardMode::full, KeyboardPage::lower);
  REQUIRE(lower.size() == 4);
  CHECK(lower[0] == std::vector<std::string_view>{"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"});
  CHECK(lower[1] == std::vector<std::string_view>{"a", "s", "d", "f", "g", "h", "j", "k", "l"});
  CHECK(lower[2] == std::vector<std::string_view>{"⇧", "z", "x", "c", "v", "b", "n", "m", "⌫"});
  CHECK(lower[3] == std::vector<std::string_view>{"123", ui_kit::kKeySpace, ui_kit::kKeyReturn});
  CHECK(ui_kit::kKeySpace == " ");
  const Rows upper = get_rows(KeyboardMode::full, KeyboardPage::upper);
  CHECK(upper[0] == std::vector<std::string_view>{"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"});
  CHECK(upper[2] == std::vector<std::string_view>{"⇧", "Z", "X", "C", "V", "B", "N", "M", "⌫"});
  for (const char* swedish : {"å", "ä", "ö", "Å", "Ä", "Ö"}) {
    CHECK_FALSE(has_key(lower, swedish));
    CHECK_FALSE(has_key(upper, swedish));
  }
  const Rows digits = get_rows(KeyboardMode::full, KeyboardPage::digits);
  CHECK(digits[2] == std::vector<std::string_view>{"#+=", ".", ",", "?", "!", "'", "⌫"});
  CHECK(digits[3] == std::vector<std::string_view>{"ABC", ui_kit::kKeySpace, ui_kit::kKeyReturn});
  const Rows symbols = get_rows(KeyboardMode::full, KeyboardPage::symbols);
  CHECK(symbols[2] == std::vector<std::string_view>{"123", ".", ",", "?", "!", "'", "⌫"});
  CHECK(symbols[3] == std::vector<std::string_view>{"ABC", ui_kit::kKeySpace, ui_kit::kKeyReturn});
}

TEST_CASE("only_the_letter_rows_pad_with_hidden_keys") {
  for (const KeyboardPage page : {KeyboardPage::digits, KeyboardPage::symbols}) {
    for (const char* key : get_keyboard_keys(KeyboardMode::full, page)) {
      CHECK(std::string_view(key) != ui_kit::kKeyHidden);
    }
  }
  int hidden = 0;
  for (const char* key : get_keyboard_keys(KeyboardMode::full, KeyboardPage::lower)) {
    hidden += std::string_view(key) == ui_kit::kKeyHidden;
  }
  CHECK(hidden == 2);  // one each side of the middle row; row 3 has none
}
