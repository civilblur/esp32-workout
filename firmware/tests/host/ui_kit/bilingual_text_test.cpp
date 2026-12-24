#include <array>
#include <string_view>

#include "doctest/doctest.h"
#include "ui_kit/bilingual_text.h"

using copy::CopyId;
using copy::Language;
using copy::LanguageMode;
using ui_kit::to_bilingual;

TEST_CASE("one language leaves the secondary empty") {
  const auto text = to_bilingual(CopyId::search, LanguageMode{Language::sv, std::nullopt});
  CHECK(text.primary == "Sök");
  CHECK(text.secondary.empty());
}
TEST_CASE("two languages put the primary first") {
  const auto text = to_bilingual(CopyId::search, LanguageMode{Language::zh_hk, Language::sv});
  CHECK(text.primary == "搜尋");
  CHECK(text.secondary == "Sök");
}
TEST_CASE("values fill both languages in their own order") {
  const std::array<std::string_view, 1> values{"7"};
  const auto text = to_bilingual(CopyId::leave_in, LanguageMode{Language::sv, Language::zh_hk}, values);
  CHECK(text.primary == "Gå om 7 min");
  CHECK(text.secondary == "距離出門 7 分鐘");
}
TEST_CASE("the same language twice shows one line") {
  const auto text = to_bilingual(CopyId::search, LanguageMode{Language::sv, Language::sv});
  CHECK(text.secondary.empty());
}
TEST_CASE("to_bilingual_once shows the value in the primary language only") {
  const std::array<std::string_view, 1> values{"13"};
  const auto text = ui_kit::to_bilingual_once(CopyId::leave_in, LanguageMode{Language::sv, Language::zh_hk}, values);
  CHECK(text.primary == "Gå om 13 min");
  CHECK(text.secondary == "距離出門 … 分鐘");
  const auto one = ui_kit::to_bilingual_once(CopyId::leave_in, LanguageMode{Language::zh_hk, std::nullopt}, values);
  CHECK(one.primary == "距離出門 13 分鐘");
  CHECK(one.secondary.empty());
}
