// Copied from esp32-music-display components/home_assistant/src/model/entity_filter.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_filter.h"

#include <algorithm>

namespace home_assistant {

namespace {

char to_lower_ascii(char character) {
  return (character >= 'A' && character <= 'Z') ? static_cast<char>(character - 'A' + 'a') : character;
}

std::string_view to_trimmed_text(std::string_view text) {
  const size_t first = text.find_first_not_of(' ');
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

bool has_text_ignoring_case(std::string_view text, std::string_view part) {
  return !std::ranges::search(text, part, {}, to_lower_ascii, to_lower_ascii).empty();
}

bool is_player_state_matching(std::string_view state, PlayerStateFilter filter) {
  switch (filter) {
    case PlayerStateFilter::all:
      return true;
    case PlayerStateFilter::active:
      return state == "playing";
    case PlayerStateFilter::available:
      return state != "unavailable";
  }
  return true;
}

}  // namespace

std::string_view get_entity_domain(std::string_view entity_id) {
  const size_t dot = entity_id.find('.');
  return dot == std::string_view::npos ? std::string_view{} : entity_id.substr(0, dot);
}

bool is_option_matching(const EntityOption& option, const EntityFilter& filter) {
  if (!filter.domain.empty() && get_entity_domain(option.entity_id) != filter.domain) return false;
  if (!is_player_state_matching(option.state, filter.player_state)) return false;
  const std::string_view search_text = to_trimmed_text(filter.search_text);
  return search_text.empty() || has_text_ignoring_case(option.name, search_text) ||
         has_text_ignoring_case(option.entity_id, search_text);
}

bool is_lead_matching(std::string_view label, const EntityFilter& filter) {
  if (!filter.domain.empty() || filter.player_state != PlayerStateFilter::all) return false;
  const std::string_view search_text = to_trimmed_text(filter.search_text);
  return search_text.empty() || has_text_ignoring_case(label, search_text);
}

std::vector<EntityOption> make_filtered_options(std::span<const EntityOption> options, const EntityFilter& filter) {
  std::vector<EntityOption> filtered;
  for (const EntityOption& option : options) {
    if (is_option_matching(option, filter)) filtered.push_back(option);
  }
  return filtered;
}

std::vector<std::string_view> make_option_domains(std::span<const EntityOption> options,
                                                  std::span<const std::string_view> domains) {
  std::vector<std::string_view> present;
  for (std::string_view domain : domains) {
    const bool has_option = std::ranges::any_of(
        options, [domain](const EntityOption& option) { return get_entity_domain(option.entity_id) == domain; });
    if (has_option) present.push_back(domain);
  }
  return present;
}

}  // namespace home_assistant
