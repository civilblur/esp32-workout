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

}  // namespace copy
