#pragma once
#include <array>
#include <span>
#include <string>
#include <string_view>

#include "copy/language.h"

namespace copy {

enum class CopyId {
#define COPY(id, sv, zh, en) id,
#include "copy/copy_table.inc"
#undef COPY
};

inline constexpr CopyId kAllCopyIds[] = {
#define COPY(id, sv, zh, en) CopyId::id,
#include "copy/copy_table.inc"
#undef COPY
};

// The words for an id; never empty for a listed id. Keeps {0}, {1} placeholders as they are.
std::string_view get_copy(CopyId id, Language language);

// get_copy with {0}, {1} ... replaced by values in order. A placeholder without a value stays as it is.
std::string format_copy(CopyId id, Language language, std::span<const std::string_view> values);

// The words before and after the {0} placeholder, without the spaces next to it, so a screen can draw the value as
// its own element with the words around it in the language's order (REQUIREMENTS I6): "Gå om {0} min" gives
// {"Gå om", "min"}, "{0} 開出" gives {"", "開出"}. Without {0}: the whole text before, nothing after.
struct SplitCopy {
  std::string_view before;
  std::string_view after;
};
SplitCopy split_copy(CopyId id, Language language);

// The words of a copy row without its {0} value, for the secondary language under a number shown once in the primary
// one (REQUIREMENTS I3, I6): "{0} 開出" gives "開出", "Avgår {0}" gives "Avgår", "Gå om {0} min" gives
// "Gå om … min" (words on both sides keep the value's place). Without {0}: the whole text.
std::string get_words(CopyId id, Language language);

// A person's name in the possessive, for {0} in birthday_of: Swedish adds "s" ("Annas"), except
// after s, x or z ("Jonas", "Max"); English adds "'s" ("Anna's", "James's"); Chinese keeps the name as it is
// ("Anna 生日").
std::string to_possessive(std::string_view name, Language language);

// The date line's birthday words (REQUIREMENTS BD7): the user's own birthday wins ("Grattis på födelsedagen!", no one else
// named); else the others in the list's order, two at most ("Annas födelsedag", "Annas och Eriks födelsedag": the
// two on one day: the names only, "Anna och Erik" / "Anna 和 Erik", the cake art saying it is a birthday; a third is
// left out). Empty when nobody has a birthday. The user's own with a name (own_name, owner 2026-12-10): "Grattis på
// födelsedagen, Mei!" / "Mei，生日快樂！".
std::string format_birthday_line(bool is_own, std::span<const std::string> names, Language language,
                                 std::string_view own_name = {});

}  // namespace copy
