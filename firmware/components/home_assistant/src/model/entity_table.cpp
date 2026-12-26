// Copied from esp32-music-display components/home_assistant/src/model/entity_table.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_table.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

namespace home_assistant {

namespace {

// A string attribute as it is (a view into the event); a number, boolean, list or object as its JSON text, written
// into `printed`; null as "".
std::string_view to_attribute_text(const cJSON& value, std::string& printed) {
  if (cJSON_IsString(&value)) {
    return value.valuestring != nullptr ? std::string_view{value.valuestring} : std::string_view{};
  }
  if (cJSON_IsNull(&value)) {
    return {};
  }
  printed = shared::to_json_text(value);
  return printed;
}

// Applies the compressed state `{"s": state, "a": {attributes}}` on top of `entity`, assigning only the values that
// differ. Whether any did.
bool apply_compressed_state(EntityState& entity, const cJSON& compressed) {
  bool is_changed = false;
  if (const cJSON* state = cJSON_GetObjectItemCaseSensitive(&compressed, "s");
      cJSON_IsString(state) && state->valuestring != nullptr && entity.state != state->valuestring) {
    entity.state = state->valuestring;
    is_changed = true;
  }
  const cJSON* attributes = cJSON_GetObjectItemCaseSensitive(&compressed, "a");
  if (!cJSON_IsObject(attributes)) {
    return is_changed;
  }
  std::string printed;
  const cJSON* attribute = nullptr;
  cJSON_ArrayForEach(attribute, attributes) {
    const std::string_view text = to_attribute_text(*attribute, printed);
    const auto found = entity.attributes.find(std::string_view{attribute->string});
    if (found == entity.attributes.end()) {
      entity.attributes.emplace(attribute->string, text);
      is_changed = true;
    } else if (found->second != text) {
      found->second = text;
      is_changed = true;
    }
  }
  return is_changed;
}

void add_changed_id(std::vector<std::string_view>& changed_ids, std::string_view entity_id) {
  if (std::ranges::find(changed_ids, entity_id) == changed_ids.end()) changed_ids.push_back(entity_id);
}

}  // namespace

shared::Result<std::vector<std::string_view>> apply_entities_event(EntityTable& table, const cJSON& event) {
  if (!cJSON_IsObject(&event)) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  const cJSON* root = &event;
  std::vector<std::string_view> changed_ids;

  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(root, "a")) {
    if (item->string == nullptr) continue;
    const std::string_view entity_id{item->string};
    EntityState entity{.entity_id = std::pmr::string{entity_id}, .state = {}, .attributes = {}};
    apply_compressed_state(entity, *item);
    const auto found = table.find(entity_id);
    if (found == table.end()) {
      table.emplace(entity_id, std::move(entity));
      add_changed_id(changed_ids, entity_id);
    } else if (found->second.state != entity.state || found->second.attributes != entity.attributes) {
      found->second = std::move(entity);
      add_changed_id(changed_ids, entity_id);
    }
  }

  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(root, "c")) {
    if (item->string == nullptr) continue;
    const std::string_view entity_id{item->string};
    auto found = table.find(entity_id);
    bool is_changed = false;
    if (found == table.end()) {
      EntityState added{.entity_id = std::pmr::string{entity_id}, .state = {}, .attributes = {}};
      found = table.emplace(entity_id, std::move(added)).first;
      is_changed = true;
    }
    EntityState& entity = found->second;
    if (const cJSON* added = cJSON_GetObjectItemCaseSensitive(item, "+"); cJSON_IsObject(added)) {
      is_changed = apply_compressed_state(entity, *added) || is_changed;
    }
    const cJSON* removed = cJSON_GetObjectItemCaseSensitive(item, "-");
    const cJSON* removed_name = nullptr;
    cJSON_ArrayForEach(removed_name, cJSON_GetObjectItemCaseSensitive(removed, "a")) {
      if (!cJSON_IsString(removed_name) || removed_name->valuestring == nullptr) continue;
      if (const auto attribute = entity.attributes.find(std::string_view{removed_name->valuestring});
          attribute != entity.attributes.end()) {
        entity.attributes.erase(attribute);
        is_changed = true;
      }
    }
    if (is_changed) add_changed_id(changed_ids, entity_id);
  }

  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(root, "r")) {
    if (cJSON_IsString(item)) {
      const auto found = table.find(std::string_view{item->valuestring});
      if (found != table.end()) {
        table.erase(found);
      }
    }
  }
  return changed_ids;
}

std::string_view get_entity_attribute(const EntityState& entity, std::string_view key) {
  const auto found = entity.attributes.find(key);
  return found == entity.attributes.end() ? std::string_view{} : std::string_view{found->second};
}

std::optional<double> parse_entity_number(std::string_view text) {
  if (text.empty()) return std::nullopt;
  const std::string copy{text};
  char* end = nullptr;
  const double value = std::strtod(copy.c_str(), &end);
  if (end != copy.c_str() + copy.size() || !std::isfinite(value)) return std::nullopt;
  return value;
}

}  // namespace home_assistant
