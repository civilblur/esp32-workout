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
  CHECK(get_copy(CopyId::colour_adjustment, Language::en) == "Color adjustment");
  CHECK(get_copy(CopyId::settings, Language::en) == "Settings");
  const SplitCopy leave_in = split_copy(CopyId::leave_in, Language::en);
  CHECK(leave_in.before == "Leave in");
  CHECK(leave_in.after == "min");
  CHECK(get_copy(CopyId::language_english, Language::en) == "English");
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
  CHECK(get_copy(CopyId::cancel, Language::zh_hk) == "取消");
}
TEST_CASE("format_copy fills values") {
  std::array<std::string_view, 1> v{"07:39"};
  CHECK(format_copy(CopyId::updated_at, Language::sv, v) == "Uppdaterad 07:39");
}
TEST_CASE("format_copy fills several values in order") {
  std::array<std::string_view, 2> v{"måndag 29 mars", "Annandag påsk"};
  CHECK(format_copy(CopyId::skipped_day, Language::sv, v) == "Ingen resa måndag 29 mars: Annandag påsk");
  CHECK(format_copy(CopyId::skipped_day, Language::zh_hk, v) == "måndag 29 mars（Annandag påsk）沒有行程");
}
TEST_CASE("a placeholder with no value stays as written") {
  CHECK(format_copy(CopyId::updated_at, Language::sv, {}) == "Uppdaterad {0}");
}
TEST_CASE("one value fills {0} and leaves {1}") {
  std::array<std::string_view, 1> v{"måndag 29 mars"};
  CHECK(format_copy(CopyId::skipped_day, Language::sv, v) == "Ingen resa måndag 29 mars: {1}");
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
TEST_CASE("leave now on a card or a row is one word (owner 2026-12-13); the big countdown keeps \"Gå nu\"") {
  CHECK(get_copy(CopyId::leave_go, Language::sv) == "Gå");
  CHECK(get_copy(CopyId::leave_go, Language::zh_hk) == "出門");
  CHECK(get_copy(CopyId::leave_now, Language::sv) == "Gå nu");
}
TEST_CASE("a name in the possessive, for a birthday") {
  CHECK(to_possessive("Anna", Language::sv) == "Annas");
  CHECK(to_possessive("Jonas", Language::sv) == "Jonas");
  CHECK(to_possessive("Max", Language::sv) == "Max");
  CHECK(to_possessive("Anna", Language::zh_hk) == "Anna");
  CHECK(to_possessive("Anna", Language::en) == "Anna's");
  CHECK(to_possessive("James", Language::en) == "James's");
  const std::array<std::string_view, 1> name{"Annas"};
  CHECK(format_copy(CopyId::birthday_of, Language::sv, name) == "Annas födelsedag");
}
TEST_CASE("the date line's birthday words: the user's own first, then two names at most") {
  const std::vector<std::string> one{"Anna"};
  const std::vector<std::string> three{"Mei", "Jonas", "Erik"};
  CHECK(format_birthday_line(true, three, Language::sv) == "Grattis på födelsedagen!");
  CHECK(format_birthday_line(true, {}, Language::zh_hk) == "生日快樂！");
  CHECK(format_birthday_line(false, one, Language::sv) == "Annas födelsedag");
  CHECK(format_birthday_line(false, one, Language::zh_hk) == "Anna 生日");
  // Two on one day: the names only, joined (owner ruling 2026-12-03); the cake art says it is a birthday.
  CHECK(format_birthday_line(false, three, Language::sv) == "Mei och Jonas");
  CHECK(format_birthday_line(false, three, Language::zh_hk) == "Mei 和 Jonas");
  CHECK(format_birthday_line(false, {}, Language::sv).empty());
}
// BD7 (owner 2026-12-10, its words a ruling): the user's own birthday with a name.
TEST_CASE("the user's own birthday with a name") {
  const std::vector<std::string> others{"Anna"};
  CHECK(format_birthday_line(true, others, Language::sv, "Mei") == "Grattis på födelsedagen, Mei!");
  CHECK(format_birthday_line(true, others, Language::zh_hk, "Mei") == "Mei，生日快樂！");
  CHECK(format_birthday_line(true, others, Language::sv, "") == "Grattis på födelsedagen!");
  CHECK(format_birthday_line(true, {}, Language::zh_hk, "") == "生日快樂！");
}
// Task 38 Task 12 (owner 2026-12-11; GLOSSARY "Cancelled vehicle"): a cancelled departure said by its vehicle, one row
// per mode, the Swedish adjective agreeing with its noun.
TEST_CASE("vehicle_cancelled_rows_exist_in_both_languages") {
  const std::array<std::string_view, 1> clock{"07:51"};
  CHECK(format_copy(CopyId::vehicle_cancelled_metro, Language::sv, clock) == "Tunnelbana för 07:51 är inställd");
  CHECK(format_copy(CopyId::vehicle_cancelled_commuter_train, Language::sv, clock) == "Pendeltåg för 07:51 är inställt");
  CHECK(format_copy(CopyId::vehicle_cancelled_tram, Language::sv, clock) == "Spårvagn för 07:51 är inställd");
  CHECK(format_copy(CopyId::vehicle_cancelled_bus, Language::sv, clock) == "Buss för 07:51 är inställd");
  CHECK(format_copy(CopyId::vehicle_cancelled_boat, Language::sv, clock) == "Båt för 07:51 är inställd");
  CHECK(format_copy(CopyId::vehicle_cancelled_train, Language::sv, clock) == "Tåg för 07:51 är inställt");
  CHECK(format_copy(CopyId::vehicle_cancelled_metro, Language::zh_hk, clock) == "07:51 班地鐵已停駛");
  CHECK(format_copy(CopyId::vehicle_cancelled_commuter_train, Language::zh_hk, clock) == "07:51 班火車已停駛");
  CHECK(format_copy(CopyId::vehicle_cancelled_tram, Language::zh_hk, clock) == "07:51 班電車已停駛");
  CHECK(format_copy(CopyId::vehicle_cancelled_bus, Language::zh_hk, clock) == "07:51 班巴士已停駛");
  CHECK(format_copy(CopyId::vehicle_cancelled_boat, Language::zh_hk, clock) == "07:51 班渡輪已停駛");
  CHECK(format_copy(CopyId::vehicle_cancelled_train, Language::zh_hk, clock) == "07:51 班火車已停駛");
}

TEST_CASE("the pause line says when it resumes, in every language (owner 2026-12-15)") {
  const std::array<std::string_view, 1> back{"mån 14 dec"};
  CHECK(format_copy(CopyId::resumes_on, Language::sv, back) == "Återupptas mån 14 dec");
  const std::array<std::string_view, 1> back_zh{"12月14日 週一"};
  CHECK(format_copy(CopyId::resumes_on, Language::zh_hk, back_zh) == "12月14日 週一 恢復");
  const std::array<std::string_view, 1> back_en{"Mon 14 Dec"};
  CHECK(format_copy(CopyId::resumes_on, Language::en, back_en) == "Resumes Mon 14 Dec");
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
