// make_dumbbell_view: see session/ui/dumbbell_view.h.
#include <algorithm>
#include <string_view>

#include "copy/copy.h"
#include "exercises/model/weight_text.h"
#include "session/ui/dumbbell_view.h"

namespace session::ui {
namespace {

using copy::CopyId;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string_view> values) {
  return copy::format_copy(id, copy::Language::en, std::span(values.begin(), values.size()));
}

std::string join_plates(const std::vector<int32_t>& plates) {
  std::string joined;
  for (const int32_t plate_g : plates) {
    if (!joined.empty()) joined += " + ";
    joined += exercises::to_kg_text(plate_g);
  }
  return joined;
}

}  // namespace

DumbbellView make_dumbbell_view(const DumbbellPlan& plan, const Handle& handle, int32_t dumbbells) {
  DumbbellView view;
  view.entered_label = get_word(CopyId::entered);
  view.loaded_label = get_word(CopyId::loaded);
  view.unit = {};  // the unit in ENTERED (KG) and LOADED (KG), as the web (UX review 2026-12-29)
  view.entered = exercises::to_kg_text(plan.entered_g);
  view.loaded = exercises::to_kg_text(plan.ideal.loaded_g);
  view.is_exact = plan.ideal.loaded_g == plan.entered_g;

  const std::string side_kg = exercises::to_kg_text((plan.ideal.loaded_g - plan.handle_g) / 2);
  view.each_side = plan.ideal.side_plates_g.empty()
                       ? format_word(CopyId::each_side_bare, {side_kg})
                       : format_word(CopyId::each_side, {side_kg, join_plates(plan.ideal.side_plates_g)});

  const std::string handle_kg = exercises::to_kg_text(plan.handle_g);
  view.drawing.handle_g = plan.handle_g;
  view.drawing.handle_label = format_word(CopyId::handle_weight, {handle_kg});
  for (const int32_t plate_g : plan.ideal.side_plates_g) {
    const bool is_missing = std::ranges::any_of(plan.shortages,
                                                [plate_g](const PlateShortage& shortage) {
                                                  return shortage.plate_g == plate_g;
                                                });
    view.drawing.side.push_back({plate_g, exercises::to_kg_text(plate_g), is_missing});
  }

  view.handle_label = get_word(CopyId::handle);
  view.handle = format_word(CopyId::handle_detail, {handle.name, handle_kg});
  view.dumbbells_label = get_word(CopyId::dumbbells);
  view.dumbbells = std::to_string(dumbbells);

  for (const PlateShortage& shortage : plan.shortages) {
    if (!view.shortage) {
      view.shortage.emplace();
    } else {
      *view.shortage += '\n';
    }
    *view.shortage += format_word(CopyId::short_of_plates,
                                  {exercises::to_kg_text(shortage.plate_g), std::to_string(shortage.needed),
                                   std::to_string(shortage.owned)});
  }

  if (!plan.other) return view;
  const std::string other_kg = exercises::to_kg_text(plan.other->loaded_g);
  view.is_use_primary = !plan.shortages.empty();
  view.other_label = get_word(view.is_use_primary ? CopyId::nearest_you_can_load
                              : plan.is_other_lighter ? CopyId::lighter
                                                      : CopyId::heavier);
  view.other_detail = plan.other->side_plates_g.empty()
                          ? format_word(CopyId::other_detail_bare, {other_kg})
                          : format_word(CopyId::other_detail, {other_kg, join_plates(plan.other->side_plates_g)});
  view.use_label = format_word(CopyId::use_weight, {other_kg});
  view.use_g = plan.other->loaded_g;
  return view;
}

DumbbellView make_no_handle_view() {
  DumbbellView view;
  view.no_handle = get_word(CopyId::no_handle);
  return view;
}

}  // namespace session::ui
