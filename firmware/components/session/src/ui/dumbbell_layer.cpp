// open_dumbbell_layer (Dumbbell.dc.html): see session/ui/session_screen.h.
#include <array>
#include <string>
#include <utility>

#include "copy/copy.h"
#include "session/ui/session_screen.h"
#include "ui_kit/widgets.h"

namespace session::ui {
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

void add_readout(lv_obj_t* row, const std::string& label, const std::string& value, const std::string& unit,
                 Tone tone) {
  const std::array<ui_kit::TextPart, 2> parts{ui_kit::TextPart{.text = value, .tone = tone},
                                              ui_kit::TextPart{.text = " " + unit, .tone = Tone::quiet, .role = Role::body}};
  ui_kit::text_line(add_field(row, label), Role::readout, parts);
}

// ENTERED → LOADED, the chips of a side, the drawing, the handle and the count.
void build_load(lv_obj_t* top, const DumbbellView& view) {
  lv_obj_t* readouts = ui_kit::line(top, Gap::columns);
  lv_obj_set_flex_align(readouts, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  add_readout(readouts, view.entered_label, view.entered, view.unit, Tone::normal);
  ui_kit::make_flow_arrow(readouts);
  add_readout(readouts, view.loaded_label, view.loaded, view.unit,
              view.shortage ? Tone::normal : Tone::accent);

  lv_obj_t* each_side = ui_kit::paragraph(top, Role::label, view.each_side);
  ui_kit::set_gap_before(each_side, Gap::under_header);
  lv_obj_t* drawing = ui_kit::make_dumbbell_drawing(top, view.drawing);
  ui_kit::set_gap_before(drawing, Gap::tight);

  lv_obj_t* equipment = add_spread_row(top, LV_FLEX_ALIGN_START);
  ui_kit::set_gap_before(equipment, view.shortage ? Gap::in_group : Gap::under_header);
  lv_obj_t* handle = add_field(equipment, view.handle_label);
  grow_in_row(handle);
  ui_kit::text_cut(handle, Role::body, view.handle);  // the handle's name is the user's own
  lv_obj_t* count = add_field(equipment, view.dumbbells_label);
  lv_obj_set_flex_align(count, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  ui_kit::text(count, Role::body, view.dumbbells);
}

void build_shortage(lv_obj_t* foot, const std::string& shortage) {
  lv_obj_t* box = ui_kit::make_outline_box(foot, Tone::warn, true);
  lv_obj_set_width(box, LV_PCT(100));
  ui_kit::paragraph(box, Role::body, shortage, Tone::warn);
}

// The other load with its USE button.
void build_choice(lv_obj_t* parent, const ui_kit::Layer& layer, const DumbbellView& view,
                  std::function<void()> on_use) {
  lv_obj_t* row = add_spread_row(parent, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_t* other = ui_kit::stack(row, Gap::tight);
  lv_obj_set_height(other, LV_SIZE_CONTENT);
  grow_in_row(other);
  ui_kit::text(other, Role::label, view.other_label);
  ui_kit::paragraph(other, Role::body, view.other_detail);
  ui_kit::make_button(
      row, {view.use_label, {}}, view.is_use_primary ? ui_kit::ButtonStyle::filled : ui_kit::ButtonStyle::plain,
      [layer, on_use = std::move(on_use)] {
        ui_kit::Layer held = layer;
        const std::function<void()> call = on_use;
        ui_kit::close_layer(held);
        if (call) call();
      },
      nullptr, true);
}

}  // namespace

void open_dumbbell_layer(lv_obj_t* screen, const DumbbellView& view, std::function<void()> on_use) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, get_word(copy::CopyId::dumbbell_load), {});
  if (!view.no_handle.empty()) {
    ui_kit::paragraph(layer.body, Role::body, view.no_handle);
    return;
  }
  // The load and its shortage scroll; USE stays under them, inside the layer however tall the load is.
  lv_obj_t* page = ui_kit::stack(layer.body, Gap::in_group);
  lv_obj_set_height(page, LV_PCT(100));
  lv_obj_t* scroll = ui_kit::make_scroll_column(page);
  lv_obj_set_height(scroll, 0);
  lv_obj_set_flex_grow(scroll, 1);
  lv_obj_set_style_pad_all(scroll, 0, 0);
  lv_obj_t* content = ui_kit::stack(scroll, Gap::under_header);
  lv_obj_set_height(content, LV_SIZE_CONTENT);
  lv_obj_t* top = ui_kit::stack(content, Gap::paragraph);
  lv_obj_set_height(top, LV_SIZE_CONTENT);
  build_load(top, view);
  lv_obj_t* foot = nullptr;
  if (view.shortage) {
    foot = ui_kit::stack(content, Gap::in_group);
    lv_obj_set_height(foot, LV_SIZE_CONTENT);
    build_shortage(foot, *view.shortage);
  }
  if (!view.use_label.empty()) build_choice(page, layer, view, std::move(on_use));

  // With room to spare the shortage stands at the foot, by the choice.
  lv_obj_update_layout(layer.body);
  const int32_t room = lv_obj_get_content_height(scroll);
  if (foot == nullptr || lv_obj_get_height(content) >= room) return;
  lv_obj_set_height(content, room);
  lv_obj_set_flex_align(content, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
}

}  // namespace session::ui
