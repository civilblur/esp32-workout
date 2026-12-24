#pragma once
// Text already chosen for the language mode: the primary language's words, and the secondary language's below them
// in two-language mode (REQUIREMENTS I3). An empty secondary means one line.
#include <span>
#include <string>
#include <string_view>

#include "copy/copy.h"
#include "copy/language.h"

namespace ui_kit {

struct BilingualText {
  std::string primary;
  std::string secondary;  // empty in one-language mode, and for text that is not ours (a network's name)
};

// The copy table's words for id in the mode's languages.
BilingualText to_bilingual(copy::CopyId id, copy::LanguageMode mode);

// The same with {0}, {1} ... filled from values, in each language's order.
BilingualText to_bilingual(copy::CopyId id, copy::LanguageMode mode, std::span<const std::string_view> values);

// The value once: the primary language with values filled in, the secondary language's words only (copy::get_words),
// so a number or time is never printed twice (REQUIREMENTS I6): "Uppdaterad 07:27" over "更新於".
BilingualText to_bilingual_once(copy::CopyId id, copy::LanguageMode mode, std::span<const std::string_view> values);

}  // namespace ui_kit
