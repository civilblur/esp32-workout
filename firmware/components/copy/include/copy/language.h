#pragma once
#include <optional>
#include <string_view>

namespace copy {

// Append-only (owner 2026-12-14, English added): a board keeps the language it has.
enum class Language { sv, zh_hk, en };

// The picker's order (Inställningar → Språk, first run's language step): Svenska, English, 廣東話.
inline constexpr Language kLanguages[] = {Language::sv, Language::en, Language::zh_hk};

// The stored and wire name ("app/lang", the phone page's {"lang": …}): "sv", "zh_hk", "en".
constexpr std::string_view to_language_code(Language language) {
  switch (language) {
    case Language::zh_hk: return "zh_hk";
    case Language::en: return "en";
    case Language::sv: break;
  }
  return "sv";
}
// The language a stored or wire name names; nullopt for anything else.
constexpr std::optional<Language> parse_language_code(std::string_view code) {
  if (code == "sv") return Language::sv;
  if (code == "zh_hk") return Language::zh_hk;
  if (code == "en") return Language::en;
  return std::nullopt;
}
// Whether a Resväg card's fixed value slot is measured in `measured` when `shown` is on screen: Swedish and
// Cantonese always (the slot those screens had before English, kept the same in both), English only when it shows
// (owner 2026-12-14: its longer words would narrow every Swedish card's left column). Tidtabell's rows measure only the
// languages on screen (owner 2026-12-15).
constexpr bool is_slot_language(Language measured, Language shown) {
  return measured != Language::en || shown == Language::en;
}
// Whether the language is written in Latin letters (Swedish, English): its numbers and words take the Latin roles.
constexpr bool is_latin(Language language) { return language != Language::zh_hk; }

// The primary language, and the smaller one shown below it in two-language mode.
struct LanguageMode {
  Language primary;
  std::optional<Language> secondary;
};

}  // namespace copy
