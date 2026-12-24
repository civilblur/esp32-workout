#include "ui_kit/bilingual_text.h"

namespace ui_kit {

BilingualText to_bilingual(copy::CopyId id, copy::LanguageMode mode) { return to_bilingual(id, mode, {}); }

BilingualText to_bilingual(copy::CopyId id, copy::LanguageMode mode, std::span<const std::string_view> values) {
  BilingualText text{copy::format_copy(id, mode.primary, values), {}};
  if (mode.secondary && *mode.secondary != mode.primary) {
    text.secondary = copy::format_copy(id, *mode.secondary, values);
  }
  return text;
}

BilingualText to_bilingual_once(copy::CopyId id, copy::LanguageMode mode, std::span<const std::string_view> values) {
  BilingualText text{copy::format_copy(id, mode.primary, values), {}};
  if (mode.secondary && *mode.secondary != mode.primary) text.secondary = copy::get_words(id, *mode.secondary);
  return text;
}

}  // namespace ui_kit
