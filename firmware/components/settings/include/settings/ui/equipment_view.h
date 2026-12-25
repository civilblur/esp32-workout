#pragma once
// What the Weight plates, Handles and Handle pages show, as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "history/model/training_state.h"
#include "settings/model/equipment_draft.h"

namespace settings::ui {

enum class EquipmentRowKind { stepper, link, segmented };

struct EquipmentRow {
  EquipmentRowKind kind;
  std::string label;   // a plate's weight, a handle's name or a setting's name
  std::string value = {};
  std::string tag = {};  // a handle's "Default"
  bool can_less = false;
  bool can_more = false;
  std::vector<std::string> options = {};  // a segmented row's
  int32_t selected = 0;
  std::function<void()> on_less = {};
  std::function<void()> on_more = {};
  std::function<void()> on_tap = {};  // a link's
  std::function<void(int32_t)> on_select = {};
};

struct EquipmentView {
  std::string title;
  std::string back;
  std::vector<EquipmentRow> rows = {};
  std::string action = {};  // the button under the rows; empty: none
  std::string question = {};  // the Handle page's confirm before the action, and its button
  std::string confirm = {};
  std::string discard_question = {};  // back's confirm while there are unsaved changes
  std::string discard = {};
  std::string save = {};  // the header's button; empty: the page saves nothing
  std::string unsaved = {};
  std::string failed = {};  // the line under the header after a refused save
  bool is_dirty = false;
  bool has_failed = false;
  std::function<void()> on_back = {};
  std::function<void()> on_save = {};
  std::function<void()> on_action = {};
};

// The layer behind ADD PLATE.
struct AddPlateView {
  std::string title;
  std::string weight;
  std::string add;
  bool can_less = false;
  bool can_more = false;
  std::function<void()> on_less = {};
  std::function<void()> on_more = {};
  std::function<void()> on_add = {};
};

EquipmentView make_plates_view(const PlatesDraft& draft);             // the rows as the draft's plates
EquipmentView make_handles_view(const history::TrainingState& state);  // the rows as the shown handles
EquipmentView make_handle_view(const HandleDraft& draft);           // Name, Weight, Count, Default
AddPlateView make_add_plate_view(int32_t weight_g);

}  // namespace settings::ui
