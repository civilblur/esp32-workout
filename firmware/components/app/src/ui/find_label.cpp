// find_label_centre, find_key_centre: a walk over the object tree of the top layer and the active screen.
#include "app/find_label.h"

#include <string>

#include "src/widgets/span/lv_span_private.h"
#include "ui_kit/text_case.h"
#include "ui_kit/widgets.h"

namespace app {
namespace {

bool is_on_display(lv_point_t point) {
  lv_display_t* display = lv_display_get_default();
  return display != nullptr && point.x >= 0 && point.y >= 0 && point.x < lv_display_get_horizontal_resolution(display) &&
         point.y < lv_display_get_vertical_resolution(display);
}

lv_point_t centre_of(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
}

// A label, span line or key shows text as given or, in the label, button and title roles, upper case
// (ui_kit::to_upper_latin1): this is the one place that knows, for the sim, the walks and the serial `tap`.
bool matches(std::string_view shown, std::string_view text) {
  return shown == text || shown == ui_kit::to_upper_latin1(text);
}

std::optional<lv_point_t> search(lv_obj_t* obj, std::string_view text, bool is_key, bool skips_typed) {
  if (obj == nullptr || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return std::nullopt;
  if (skips_typed && lv_obj_check_type(obj, &lv_textarea_class)) return std::nullopt;
  if (is_key) {
    for (const std::string& wanted : {std::string(text), ui_kit::to_upper_latin1(text)}) {
      if (const auto key = ui_kit::get_keyboard_key_centre(obj, wanted); key && is_on_display(*key)) return key;
      if (const auto key = ui_kit::get_number_pad_key_centre(obj, wanted); key && is_on_display(*key)) return key;
    }
  } else if (lv_obj_check_type(obj, &lv_spangroup_class)) {
    // A text_line: its parts' words joined ("07:51" struck, then " 07:55").
    std::string joined;
    for (uint32_t index = 0; index < lv_spangroup_get_span_count(obj); ++index) {
      const lv_span_t* span = lv_spangroup_get_child(obj, static_cast<int32_t>(index));
      if (span->txt != nullptr) joined += span->txt;
    }
    if (matches(joined, text)) {
      const lv_point_t centre = centre_of(obj);
      if (is_on_display(centre)) return centre;
    }
  } else if (lv_obj_check_type(obj, &lv_label_class)) {
    const char* label_text = lv_label_get_text(obj);
    if (label_text != nullptr && matches(label_text, text)) {
      const lv_point_t centre = centre_of(obj);
      if (is_on_display(centre)) return centre;
    }
  }
  const uint32_t count = lv_obj_get_child_count(obj);
  for (uint32_t index = 0; index < count; ++index) {
    if (const auto found = search(lv_obj_get_child(obj, static_cast<int32_t>(index)), text, is_key, skips_typed)) {
      return found;
    }
  }
  return std::nullopt;
}

// The text typed into a text area is the last choice: a search step reopened with "Skarpnäck" typed also lists
// "Skarpnäck" as a row, and the row is what a finger tapping that word means.
std::optional<lv_point_t> search_layers(std::string_view text, bool is_key) {
  for (const bool skips_typed : {true, false}) {
    for (lv_obj_t* root : {lv_layer_top(), lv_screen_active()}) {
      if (root == nullptr) continue;
      lv_obj_update_layout(root);
      if (const auto found = search(root, text, is_key, skips_typed)) return found;
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<lv_point_t> find_key_centre(std::string_view text) { return search_layers(text, true); }

std::optional<lv_point_t> find_label_centre(std::string_view text) {
  if (const auto label = search_layers(text, false)) return label;
  return find_key_centre(text);
}

}  // namespace app
