#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "copy/copy.h"
#include "doctest/doctest.h"

using namespace copy;

namespace {
// The {n} placeholders of a text, in order of n.
std::vector<char> get_placeholders(std::string_view text) {
  std::vector<char> found;
  for (size_t i = 0; i + 2 < text.size(); ++i) {
    if (text[i] == '{' && text[i + 1] >= '0' && text[i + 1] <= '9' && text[i + 2] == '}') found.push_back(text[i + 1]);
  }
  std::sort(found.begin(), found.end());
  return found;
}
}  // namespace

TEST_CASE("every copy id has every language") {
  for (CopyId id : kAllCopyIds) {
    CHECK(!get_copy(id, Language::sv).empty());
    CHECK(!get_copy(id, Language::zh_hk).empty());
    CHECK(!get_copy(id, Language::en).empty());
  }
}

TEST_CASE("English fills the same values as Swedish (owner 2026-12-14: no row falls back to Swedish)") {
  for (CopyId id : kAllCopyIds) {
    CAPTURE(get_copy(id, Language::sv));
    CHECK(get_placeholders(get_copy(id, Language::en)) == get_placeholders(get_copy(id, Language::sv)));
  }
}

TEST_CASE("English words (American English, owner 2026-12-15; iOS style)") {
  CHECK(get_copy(CopyId::cancelled, Language::en) == "Canceled");
  CHECK(get_copy(CopyId::settings, Language::en) == "Settings");
  const SplitCopy leave_in = split_copy(CopyId::leave_in, Language::en);
  CHECK(leave_in.before == "Leave in");
  CHECK(leave_in.after == "min");
}

TEST_CASE("the language's stored name: append-only, a board keeps the one it has") {
  CHECK(to_language_code(Language::sv) == "sv");
  CHECK(to_language_code(Language::zh_hk) == "zh_hk");
  CHECK(to_language_code(Language::en) == "en");
  CHECK(parse_language_code("en") == Language::en);
  CHECK(parse_language_code("zh_hk") == Language::zh_hk);
  CHECK(parse_language_code("sv") == Language::sv);
  CHECK(!parse_language_code("fr").has_value());
  CHECK(static_cast<int>(Language::sv) == 0);
  CHECK(static_cast<int>(Language::zh_hk) == 1);
}
TEST_CASE("leave_in words wrap the number in each language's order") {
  CHECK(get_copy(CopyId::leave_in, Language::sv) == "Gå om {0} min");
  CHECK(get_copy(CopyId::leave_in, Language::zh_hk) == "距離出門 {0} 分鐘");
}
TEST_CASE("cancelled is not iOS's cancel") {
  CHECK(get_copy(CopyId::cancelled, Language::zh_hk) == "已取消");
}
TEST_CASE("format_copy fills values") {
  std::array<std::string_view, 1> v{"07:39"};
  CHECK(format_copy(CopyId::leave_at, Language::sv, v) == "Gå 07:39");
  CHECK(format_copy(CopyId::wifi_cant_join, Language::en, v) == "Can't join 07:39");
}
TEST_CASE("a placeholder with no value stays as written") {
  CHECK(format_copy(CopyId::leave_at, Language::sv, {}) == "Gå {0}");
}
TEST_CASE("split_copy gives the words before and after the value") {
  const SplitCopy sv = split_copy(CopyId::leave_in, Language::sv);
  CHECK(sv.before == "Gå om");
  CHECK(sv.after == "min");
  const SplitCopy zh = split_copy(CopyId::leave_in, Language::zh_hk);
  CHECK(zh.before == "距離出門");
  CHECK(zh.after == "分鐘");
  CHECK(split_copy(CopyId::leave_at, Language::sv).before == "Gå");
  CHECK(split_copy(CopyId::leave_at, Language::sv).after.empty());
  CHECK(split_copy(CopyId::leave_at, Language::zh_hk).after == "出門");
}
TEST_CASE("split_copy without a value keeps the whole text before it") {
  const SplitCopy split = split_copy(CopyId::leave_now, Language::sv);
  CHECK(split.before == "Gå nu");
  CHECK(split.after.empty());
}
TEST_CASE("get_words leaves the value out: the secondary language's words under a number shown once") {
  CHECK(get_words(CopyId::leave_in, Language::zh_hk) == "距離出門 … 分鐘");
  CHECK(get_words(CopyId::leave_at, Language::zh_hk) == "出門");
  CHECK(get_words(CopyId::leave_in, Language::sv) == "Gå om … min");
  CHECK(get_words(CopyId::leave_at, Language::sv) == "Gå");
  CHECK(get_words(CopyId::leave_now, Language::sv) == "Gå nu");
}
TEST_CASE("the workout tab names and the boot heading are English in every language") {
  const struct {
    CopyId id;
    std::string_view text;
  } rows[] = {{CopyId::tab_home, "HOME"},         {CopyId::tab_routines, "ROUTINES"},
              {CopyId::tab_stats, "STATS"},       {CopyId::tab_music, "MUSIC"},
              {CopyId::tab_settings, "SETTINGS"}, {CopyId::boot_heading, "SIBYL SYSTEM OS"}};
  for (const auto& row : rows) {
    CHECK(get_copy(row.id, Language::en) == row.text);
    CHECK(get_copy(row.id, Language::sv) == row.text);
    CHECK(get_copy(row.id, Language::zh_hk) == row.text);
  }
}
TEST_CASE("the copy table keeps its own case; the role upper-cases on screen") {
  CHECK(get_copy(CopyId::join, Language::en) == "Join");
  CHECK(get_copy(CopyId::wifi_choose, Language::en) == "Choose your network");
}
