// Copied from esp32-music-display components/home_assistant/src/model/entity_label.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_label.h"

namespace home_assistant {

std::string make_custom_label(std::string_view typed_text) {
  constexpr std::string_view kSpaces = " \t";
  const std::size_t first = typed_text.find_first_not_of(kSpaces);
  if (first == std::string_view::npos) return {};
  const std::size_t last = typed_text.find_last_not_of(kSpaces);
  return std::string(typed_text.substr(first, last - first + 1));
}

std::string to_shown_label(std::string_view custom_label, std::string_view default_label) {
  return std::string(custom_label.empty() ? default_label : custom_label);
}

}  // namespace home_assistant
