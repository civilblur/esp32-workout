// open_dumbbell_layer, update_dumbbell_layer (Dumbbell.dc.html, docs/mockups/dumbbell-motion.html): see
// session/ui/session_screen.h.
#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "copy/copy.h"
#include "session/ui/session_screen.h"
#include "ui_kit/widgets.h"

namespace session::ui {

// The open layer's parts that a new view changes.
struct DumbbellLayerState {
  ui_kit::Layer layer{};
  DumbbellLayerActions actions;
  lv_obj_t* stepper = nullptr;  // ENTERED
  lv_obj_t* loaded = nullptr;   // LOADED's figure and unit
  lv_obj_t* each_side = nullptr;
  int32_t each_side_px = 0;  // the tallest the EACH SIDE line has been
  lv_obj_t* drawing = nullptr;
  lv_obj_t* equipment = nullptr;  // the handle and the count
  lv_obj_t* scroll = nullptr;
  lv_obj_t* content = nullptr;  // the load, then the shortage
  lv_obj_t* foot = nullptr;     // the shortage
  lv_obj_t* use_part = nullptr;
};

namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

std::string get_word(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// A label above its value, as wide as the wider of the two.
lv_obj_t* add_field(lv_obj_t* parent, const std::string& label) {
  lv_obj_t* field = ui_kit::stack(parent, Gap::tight);
  lv_obj_set_size(field, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  ui_kit::text(field, Role::label, label);
  return field;
}

// A row across the layer: its first item at the left, its last at the right.
lv_obj_t* add_spread_row(lv_obj_t* parent, lv_flex_align_t cross) {
  lv_obj_t* row = ui_kit::line(parent, Gap::columns);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, cross, cross);
  return row;
}

void grow_in_row(lv_obj_t* obj) {
  lv_obj_set_width(obj, 0);
  lv_obj_set_flex_grow(obj, 1);
}

// LOADED's figure: accent when the plates are owned, the unit quiet.
std::array<ui_kit::TextPart, 2> make_loaded_parts(const DumbbellView& view) {
  return {ui_kit::TextPart{.text = view.loaded, .tone = view.shortage ? Tone::normal : Tone::accent},
          ui_kit::TextPart{.text = " " + view.unit, .tone = Tone::quiet, .role = Role::body}};
}

// ENTERED (a stepper) → LOADED, the plates of a side, the drawing, the handle and the count.
void build_load(DumbbellLayerState& state, lv_obj_t* top, const DumbbellView& view) {
  lv_obj_t* readouts = ui_kit::line(top, Gap::columns);
  lv_obj_set_flex_align(readouts, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_t* entered = add_field(readouts, view.entered_label);
  state.stepper = ui_kit::make_stepper(entered,
                                       {.value = view.entered,
                                        .unit = view.unit,
                                        .can_less = view.can_less,
                                        .can_more = view.can_more,
                                        .on_less = state.actions.on_less,
                                        .on_more = state.actions.on_more,
                                        .is_wide = true});
  ui_kit::make_flow_arrow(readouts);
  const auto parts = make_loaded_parts(view);
  lv_obj_t* loaded = add_field(readouts, view.loaded_label);
  state.loaded = ui_kit::text_line(loaded, Role::readout, parts);
  // ENTERED and LOADED as tall as each other, their labels at the top and their values at the foot: the labels share a
  // line and so do the values' feet.
  lv_obj_update_layout(readouts);
  const int32_t height = std::max(lv_obj_get_height(entered), lv_obj_get_height(loaded));
  for (lv_obj_t* field : {entered, loaded}) {
    lv_obj_set_height(field, height);
    lv_obj_set_flex_align(field, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  }

  state.each_side = ui_kit::paragraph(top, Role::label, view.each_side);
  ui_kit::set_gap_before(state.each_side, Gap::under_header);
  state.drawing = ui_kit::make_dumbbell_drawing(top, view.drawing);
  ui_kit::set_gap_before(state.drawing, Gap::tight);

  lv_obj_t* equipment = add_spread_row(top, LV_FLEX_ALIGN_START);
  state.equipment = equipment;
  lv_obj_t* handle = add_field(equipment, view.handle_label);
  grow_in_row(handle);
  ui_kit::text_cut(handle, Role::body, view.handle);  // the handle's name is the user's own
  lv_obj_t* count = add_field(equipment, view.dumbbells_label);
  lv_obj_set_flex_align(count, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  ui_kit::text(count, Role::body, view.dumbbells);
}

// The shortage under the load: at the foot by the choice when there is room to spare.
void place_shortage(DumbbellLayerState& state, const DumbbellView& view) {
  if (state.foot != nullptr) {
    lv_obj_delete(state.foot);
    state.foot = nullptr;
  }
  lv_obj_set_height(state.content, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(state.content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  ui_kit::set_gap_before(state.equipment, view.shortage ? Gap::in_group : Gap::under_header);
  if (view.shortage) {
    state.foot = ui_kit::stack(state.content, Gap::in_group);
    lv_obj_set_height(state.foot, LV_SIZE_CONTENT);
    lv_obj_t* box = ui_kit::make_outline_box(state.foot, Tone::warn, true);
    lv_obj_set_width(box, LV_PCT(100));
    ui_kit::paragraph(box, Role::body, *view.shortage, Tone::warn);
  }
  lv_obj_update_layout(state.layer.body);
  const int32_t room = lv_obj_get_content_height(state.scroll);
  if (state.foot == nullptr || lv_obj_get_height(state.content) >= room) return;
  lv_obj_set_height(state.content, room);
  lv_obj_set_flex_align(state.content, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
}

// The other load with its USE button (none for an exact load).
void place_choice(DumbbellLayerState& state, const DumbbellView& view) {
  lv_obj_clean(state.use_part);
  if (view.use_label.empty()) return;
  lv_obj_t* row = add_spread_row(state.use_part, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_t* other = ui_kit::stack(row, Gap::tight);
  lv_obj_set_height(other, LV_SIZE_CONTENT);
  grow_in_row(other);
  ui_kit::text(other, Role::label, view.other_label);
  ui_kit::paragraph(other, Role::body, view.other_detail);
  ui_kit::make_button(
      row, {view.use_label, {}}, view.is_use_primary ? ui_kit::ButtonStyle::filled : ui_kit::ButtonStyle::plain,
      [layer = state.layer, on_use = state.actions.on_use, weight_g = view.use_g] {
        ui_kit::Layer held = layer;
        const std::function<void(int32_t)> call = on_use;
        ui_kit::close_layer(held);
        if (call) call(weight_g);
      },
      nullptr, true);
}

// The EACH SIDE line never gets lower again while the layer is open, so the drawing under it moves at most once, down.
void hold_each_side(DumbbellLayerState& state) {
  lv_obj_update_layout(state.layer.body);
  state.each_side_px = std::max(state.each_side_px, lv_obj_get_height(state.each_side));
  lv_obj_set_style_min_height(state.each_side, state.each_side_px, 0);
}

}  // namespace

DumbbellLayerRef open_dumbbell_layer(lv_obj_t* screen, const DumbbellView& view, DumbbellLayerActions actions) {
  auto state = std::make_shared<DumbbellLayerState>();
  state->actions = std::move(actions);
  state->layer = ui_kit::open_layer(screen, get_word(copy::CopyId::dumbbell_load), {});
  if (!view.no_handle.empty()) {
    ui_kit::paragraph(state->layer.body, Role::body, view.no_handle);
    return state;
  }
  // The load and its shortage scroll; USE stays under them, inside the layer however tall the load is.
  const auto [scroll, use_part] = ui_kit::split_layer_body(state->layer);
  state->scroll = scroll;
  state->use_part = use_part;
  state->content = ui_kit::stack(scroll, Gap::under_header);
  lv_obj_set_height(state->content, LV_SIZE_CONTENT);
  lv_obj_t* top = ui_kit::stack(state->content, Gap::paragraph);
  lv_obj_set_height(top, LV_SIZE_CONTENT);
  build_load(*state, top, view);
  place_choice(*state, view);
  place_shortage(*state, view);
  hold_each_side(*state);
  return state;
}

bool is_dumbbell_layer_open(const DumbbellLayerRef& layer) {
  return layer != nullptr && layer->layer.is_alive != nullptr && *layer->layer.is_alive;
}

void update_dumbbell_layer(const DumbbellLayerRef& layer, const DumbbellView& view) {
  if (!is_dumbbell_layer_open(layer) || layer->drawing == nullptr || !view.no_handle.empty()) return;
  DumbbellLayerState& state = *layer;
  ui_kit::update_stepper(state.stepper, view.entered, view.can_less, view.can_more);
  const auto parts = make_loaded_parts(view);
  ui_kit::update_text_line(state.loaded, parts);
  ui_kit::set_text(state.each_side, view.each_side);
  ui_kit::update_dumbbell_drawing(state.drawing, view.drawing);
  place_choice(state, view);
  place_shortage(state, view);
  hold_each_side(state);
}

}  // namespace session::ui
