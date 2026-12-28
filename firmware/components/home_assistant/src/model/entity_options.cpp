// Copied from esp32-music-display components/home_assistant/src/model/entity_options.cpp at a4cb6b61; changed: options' strings std::pmr; parse_notify_options added (the same array walk); the R33 caps (the notify element by its leading domain key); sort_options_by_name; is_same_entity
#include "home_assistant/model/entity_options.h"

#include <algorithm>
#include <optional>
#include <string>

#include "shared/model/json.h"

namespace home_assistant {

namespace {

char to_lower_ascii(char character) {
  return (character >= 'A' && character <= 'Z') ? static_cast<char>(character - 'A' + 'a') : character;
}

bool is_name_before(const EntityOption& left, const EntityOption& right) {
  const bool is_less = std::ranges::lexicographical_compare(
      left.name, right.name, [](char a, char b) { return to_lower_ascii(a) < to_lower_ascii(b); });
  const bool is_greater = std::ranges::lexicographical_compare(
      right.name, left.name, [](char a, char b) { return to_lower_ascii(a) < to_lower_ascii(b); });
  if (is_less != is_greater) {
    return is_less;
  }
  return left.entity_id < right.entity_id;
}

size_t skip_spaces(std::string_view text, size_t at) {
  while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t')) {
    ++at;
  }
  return at;
}

// The index just past the JSON value starting at `at` (an object, array, string or bare word), without parsing it.
std::optional<size_t> find_value_end(std::string_view text, size_t at) {
  int depth = 0;
  bool is_in_string = false;
  for (size_t index = at; index < text.size(); ++index) {
    const char character = text[index];
    if (is_in_string) {
      if (character == '\\') {
        ++index;
      } else if (character == '"') {
        is_in_string = false;
        if (depth == 0) return index + 1;
      }
      continue;
    }
    switch (character) {
      case '"':
        is_in_string = true;
        break;
      case '{':
      case '[':
        ++depth;
        break;
      case '}':
      case ']':
        if (depth == 0) return index;  // a bare word ending at its container's close
        if (--depth == 0) return index + 1;
        break;
      case ',':
        if (depth == 0) return index;
        break;
      default:
        break;
    }
  }
  return std::nullopt;
}

// Cheap check before parsing a state: does its text mention "<domain>. for any domain?
bool has_any_domain_text(std::string_view state_json, std::span<const std::string_view> domains) {
  return std::ranges::any_of(domains, [state_json](std::string_view domain) {
    return state_json.find("\"" + std::string{domain} + ".") != std::string_view::npos;
  });
}

bool is_in_domains(std::string_view entity_id, std::span<const std::string_view> domains) {
  return std::ranges::any_of(domains, [entity_id](std::string_view domain) {
    return entity_id.size() > domain.size() && entity_id.starts_with(domain) && entity_id[domain.size()] == '.';
  });
}

// Whether `text` at `at` starts with `word` (after any spaces); `at` is moved past it if so.
bool take_word(std::string_view text, size_t& at, std::string_view word) {
  const size_t start = skip_spaces(text, at);
  if (text.substr(start, word.size()) != word) return false;
  at = start + word.size();
  return true;
}

// Whether a /api/services element is the notify domain by its own leading key (Home Assistant writes "domain" first),
// not by a "domain":"notify" nested somewhere inside it.
bool is_notify_domain_element(std::string_view element_json) {
  size_t at = 0;
  return take_word(element_json, at, "{") && take_word(element_json, at, "\"domain\"") &&
         take_word(element_json, at, ":") && take_word(element_json, at, "\"notify\"");
}

}  // namespace

bool is_same_entity(const std::optional<EntityOption>& a, const std::optional<EntityOption>& b) {
  if (!a || !b) return a.has_value() == b.has_value();
  return a->entity_id == b->entity_id && a->name == b->name;
}

void sort_options_by_name(std::vector<EntityOption>& options) { std::ranges::sort(options, is_name_before); }

shared::Result<std::vector<EntityOption>> parse_entity_options(std::string_view states_json,
                                                               std::span<const std::string_view> domains) {
  size_t at = skip_spaces(states_json, 0);
  if (at >= states_json.size() || states_json[at] != '[') {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  at = skip_spaces(states_json, at + 1);
  std::vector<EntityOption> options;
  while (at < states_json.size() && states_json[at] != ']') {
    const std::optional<size_t> end = find_value_end(states_json, at);
    if (!end || *end == at) {  // no value there (a stray "}"): it would never move on
      return std::unexpected(shared::Error::protocol_invalid);
    }
    const std::string_view state_json = states_json.substr(at, *end - at);
    if (has_any_domain_text(state_json, domains)) {
      auto parsed = shared::parse_json(state_json);
      if (!parsed) {
        return std::unexpected(parsed.error());
      }
      const std::optional<std::string> entity_id = shared::get_json_string(parsed->get(), "entity_id");
      if (entity_id && is_in_domains(*entity_id, domains)) {
        const cJSON* attributes = cJSON_GetObjectItemCaseSensitive(parsed->get(), "attributes");
        if (options.size() >= kPickerOptionsMax) {
          return std::unexpected(shared::Error::too_large);
        }
        EntityOption& option = options.emplace_back();
        option.entity_id = *entity_id;
        option.name = shared::get_json_string(attributes, "friendly_name").value_or(*entity_id);
        option.state = shared::get_json_string(parsed->get(), "state").value_or("");
        option.device_class = shared::get_json_string(attributes, "device_class").value_or("");
        option.unit = shared::get_json_string(attributes, "unit_of_measurement").value_or("");
      }
    }
    at = skip_spaces(states_json, *end);
    if (at < states_json.size() && states_json[at] == ',') {
      at = skip_spaces(states_json, at + 1);
    }
  }
  if (at >= states_json.size()) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  std::ranges::sort(options, is_name_before);
  return options;
}

shared::Result<std::vector<EntityOption>> parse_notify_options(std::string_view services_json) {
  size_t at = skip_spaces(services_json, 0);
  if (at >= services_json.size() || services_json[at] != '[') {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  at = skip_spaces(services_json, at + 1);
  std::vector<EntityOption> options;
  while (at < services_json.size() && services_json[at] != ']') {
    const std::optional<size_t> end = find_value_end(services_json, at);
    if (!end || *end == at) {
      return std::unexpected(shared::Error::protocol_invalid);
    }
    const std::string_view domain_json = services_json.substr(at, *end - at);
    if (domain_json.find("\"notify\"") != std::string_view::npos) {
      // Only the notify domain is parsed whole, and only up to the cap. A larger element is refused when it is the
      // notify domain (its own leading "domain" key) and skipped when it only mentions "notify".
      if (domain_json.size() > kNotifyDomainMaxBytes) {
        if (is_notify_domain_element(domain_json)) {
          return std::unexpected(shared::Error::too_large);
        }
        at = skip_spaces(services_json, *end);
        if (at < services_json.size() && services_json[at] == ',') at = skip_spaces(services_json, at + 1);
        continue;
      }
      auto parsed = shared::parse_json(domain_json);
      if (!parsed) {
        return std::unexpected(parsed.error());
      }
      if (shared::get_json_string(parsed->get(), "domain") == "notify") {
        const cJSON* services = cJSON_GetObjectItemCaseSensitive(parsed->get(), "services");
        const cJSON* service = nullptr;
        cJSON_ArrayForEach(service, services) {
          if (service->string == nullptr) continue;
          if (options.size() >= kPickerOptionsMax) {
            return std::unexpected(shared::Error::too_large);
          }
          EntityOption& option = options.emplace_back();
          option.entity_id = "notify." + std::string(service->string);
          option.name = service->string;
        }
      }
    }
    at = skip_spaces(services_json, *end);
    if (at < services_json.size() && services_json[at] == ',') {
      at = skip_spaces(services_json, at + 1);
    }
  }
  if (at >= services_json.size()) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  std::ranges::sort(options, is_name_before);
  return options;
}

}  // namespace home_assistant
