// Copied from esp32-music-display components/home_assistant/src/model/entity_picker.cpp at a4cb6b61; changed: options' strings are std::pmr (copied into the items)
#include "home_assistant/model/entity_picker.h"

#include "home_assistant/model/entity_table.h"
#include "home_assistant/model/value_placeholder.h"

namespace home_assistant {

namespace {

std::string to_state_text(const EntityOption& option) {
  if (parse_entity_number(option.state)) return to_value_text(option.state, option.unit);
  std::string text{option.state};
  if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
    text[0] = static_cast<char>(text[0] - 'a' + 'A');
  }
  return text;
}

}  // namespace

std::vector<EntityPickerItem> make_picker_items(std::span<const EntityOption> options,
                                                std::string_view selected_entity_id, bool is_state_loading) {
  std::vector<EntityPickerItem> items;
  items.reserve(options.size());
  for (const EntityOption& option : options) {
    const std::string state_text = is_state_loading
                                       ? make_value_placeholder(option.entity_id, option.device_class, option.unit)
                                       : to_state_text(option);
    items.push_back(EntityPickerItem{std::string(option.name), std::string(option.entity_id), state_text,
                                     option.entity_id == selected_entity_id});
  }
  return items;
}

}  // namespace home_assistant
