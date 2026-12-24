#include "copy/copy.h"

#include <cstddef>
#include <iterator>
#include <string>

namespace copy {

namespace {
struct Entry {
  std::string_view sv;
  std::string_view zh_hk;
  std::string_view en;
};

constexpr Entry kTable[] = {
#define COPY(id, sv, zh, en) {sv, zh, en},
#include "copy/copy_table.inc"
#undef COPY
};
static_assert(std::size(kTable) == std::size(kAllCopyIds), "one table row per CopyId");
}  // namespace

std::string_view get_copy(CopyId id, Language language) {
  const Entry& entry = kTable[static_cast<std::size_t>(id)];
  switch (language) {
    case Language::zh_hk: return entry.zh_hk;
    case Language::en: return entry.en;
    case Language::sv: break;
  }
  return entry.sv;
}

std::string format_copy(CopyId id, Language language, std::span<const std::string_view> values) {
  const std::string_view text = get_copy(id, language);
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '{' && i + 2 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '9' && text[i + 2] == '}') {
      const auto index = static_cast<std::size_t>(text[i + 1] - '0');
      if (index < values.size()) {
        out += values[index];
        i += 2;
        continue;
      }
    }
    out += text[i];
  }
  return out;
}

SplitCopy split_copy(CopyId id, Language language) {
  const std::string_view text = get_copy(id, language);
  const std::size_t at = text.find("{0}");
  if (at == std::string_view::npos) return {text, {}};
  std::string_view before = text.substr(0, at);
  std::string_view after = text.substr(at + 3);
  while (!before.empty() && before.back() == ' ') before.remove_suffix(1);
  while (!after.empty() && after.front() == ' ') after.remove_prefix(1);
  return {before, after};
}

std::string get_words(CopyId id, Language language) {
  const SplitCopy split = split_copy(id, language);
  if (split.before.empty()) return std::string(split.after);
  if (split.after.empty()) return std::string(split.before);
  return std::string(split.before) + " … " + std::string(split.after);
}

std::string to_possessive(std::string_view name, Language language) {
  std::string out(name);
  if (out.empty() || language == Language::zh_hk) return out;
  if (language == Language::en) return out + "'s";
  const char last = out.back();
  if (last == 's' || last == 'S' || last == 'x' || last == 'X' || last == 'z' || last == 'Z') return out;
  return out + "s";
}

std::string format_birthday_line(bool is_own, std::span<const std::string> names, Language language,
                                 std::string_view own_name) {
  if (is_own && !own_name.empty()) {
    const std::array<std::string_view, 1> values{own_name};
    return format_copy(CopyId::happy_birthday_named, language, values);
  }
  if (is_own) return std::string(get_copy(CopyId::happy_birthday, language));
  if (names.empty()) return {};
  const std::string first = to_possessive(names[0], language);
  if (names.size() == 1) {
    const std::array<std::string_view, 1> values{first};
    return format_copy(CopyId::birthday_of, language, values);
  }
  // Two on one day: the names only (owner ruling 2026-12-03); the cake art says it is a birthday.
  const std::array<std::string_view, 2> values{names[0], names[1]};
  return format_copy(CopyId::names_of_two, language, values);
}

}  // namespace copy
