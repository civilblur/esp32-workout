// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_picker.h at a4cb6b61; changed: nothing
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_options.h"

namespace home_assistant {

// One entity picker row; `main` maps it to `ui_kit::PickerItem` field by field.
struct EntityPickerItem {
  std::string name;         // friendly name
  std::string detail_text;  // entity_id
  std::string state_text;   // state, first letter upper-case, e.g. "Playing"; a number with its unit, e.g. "612 ppm"
  bool is_selected = false;
};

// One row per option, in the options' order; the row whose entity_id is `selected_entity_id` is selected. While the
// states load (`is_state_loading`: the stored list shows), each state is its value placeholder (make_value_placeholder:
// `···· ppm`, `[ ······· ]`, …), so the rows keep their shape when the states arrive.
std::vector<EntityPickerItem> make_picker_items(std::span<const EntityOption> options,
                                                std::string_view selected_entity_id, bool is_state_loading = false);

}  // namespace home_assistant
