// make_plates_view and the others: see settings/ui/equipment_view.h.
#include <array>
#include <string_view>

#include "copy/copy.h"
#include "exercises/model/weight_text.h"
#include "settings/ui/equipment_view.h"

namespace settings::ui {
namespace {

using copy::CopyId;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

std::string get_kg_text(int32_t grams) { return format_text(CopyId::kg_value, exercises::to_kg_text(grams)); }

EquipmentView make_page_view(std::string title) { return {.title = std::move(title), .back = get_text(CopyId::back)}; }

void add_save(EquipmentView& view, bool is_dirty) {
  view.save = get_text(CopyId::save);
  view.unsaved = get_text(CopyId::unsaved);
  view.failed = get_text(CopyId::save_failed);
  view.discard_question = get_text(CopyId::discard_question);
  view.discard = get_text(CopyId::discard);
  view.is_dirty = is_dirty;
}

EquipmentRow make_stepper_row(std::string label, std::string value, int32_t number, StepLimits limits) {
  return {.kind = EquipmentRowKind::stepper,
          .label = std::move(label),
          .value = std::move(value),
          .can_less = number > limits.min,
          .can_more = number < limits.max};
}

}  // namespace

EquipmentView make_plates_view(const PlatesDraft& draft) {
  EquipmentView view = make_page_view(get_text(CopyId::weight_plates));
  for (const session::WeightPlate& plate : draft.plates) {
    view.rows.push_back(make_stepper_row(get_kg_text(plate.weight_g), std::to_string(plate.count), plate.count,
                                         get_plate_count_limits()));
  }
  view.action = get_text(CopyId::add_plate);
  add_save(view, draft.is_dirty);
  return view;
}

EquipmentView make_handles_view(const history::TrainingState& state) {
  EquipmentView view = make_page_view(get_text(CopyId::handles));
  for (const session::Handle& handle : state.handles) {
    if (handle.is_hidden) continue;
    const std::string weight = exercises::to_kg_text(handle.weight_g);
    const std::string count = std::to_string(handle.count);
    const std::array<std::string_view, 2> values{weight, count};
    view.rows.push_back({.kind = EquipmentRowKind::link,
                         .label = handle.name,
                         .value = copy::format_copy(CopyId::handle_value, copy::Language::en, values),
                         .tag = handle.is_default ? get_text(CopyId::default_tag) : std::string()});
  }
  view.action = get_text(CopyId::add_handle);
  return view;
}

EquipmentView make_handle_view(const HandleDraft& draft) {
  const session::Handle& handle = draft.handle;
  EquipmentView view = make_page_view(get_text(draft.is_new ? CopyId::new_handle : CopyId::handle));
  view.rows.push_back({.kind = EquipmentRowKind::link, .label = get_text(CopyId::name), .value = handle.name});
  // Weight (kg): the unit in the label, the number alone (owner 2026-12-29, as the web's).
  view.rows.push_back(make_stepper_row(get_text(CopyId::weight), exercises::to_kg_text(handle.weight_g), handle.weight_g,
                                       get_handle_weight_limits()));
  view.rows.push_back(make_stepper_row(get_text(CopyId::count), std::to_string(handle.count), handle.count,
                                       get_handle_count_limits()));
  view.rows.push_back({.kind = EquipmentRowKind::segmented,
                       .label = get_text(CopyId::default_row),
                       .options = {get_text(CopyId::no), get_text(CopyId::yes)},
                       .selected = handle.is_default ? 1 : 0});
  add_save(view, draft.is_dirty);
  if (!draft.is_new) {
    view.action = get_text(CopyId::delete_handle);
    view.question = format_text(CopyId::delete_named, handle.name);
    view.confirm = get_text(CopyId::delete_action);
  }
  return view;
}

AddPlateView make_add_plate_view(int32_t weight_g) {
  const StepLimits limits = get_plate_weight_limits();
  return {.title = get_text(CopyId::add_plate),
          .weight = get_kg_text(weight_g),
          .add = get_text(CopyId::add),
          .can_less = weight_g > limits.min,
          .can_more = weight_g < limits.max};
}

}  // namespace settings::ui
