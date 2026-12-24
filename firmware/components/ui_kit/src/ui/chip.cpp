// make_chip: iOS filter chip, an icon above its word.
#include <string>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kPadHor = kSpace12;

void show_state(lv_obj_t* chip, bool is_on) {
  lv_obj_set_style_bg_color(chip, is_on ? kColorAccent : kColorFill, 0);
  for (uint32_t index = 0; index < lv_obj_get_child_count(chip); ++index) {
    lv_obj_set_style_text_color(lv_obj_get_child(chip, static_cast<int32_t>(index)), is_on ? kColorOnFill : kColorLabel,
                                0);
  }
}

}  // namespace

lv_obj_t* make_chip(lv_obj_t* parent, const char* icon, std::string_view word, bool is_on,
                    std::function<void(bool)> on_change) {
  lv_obj_t* chip = line(parent, Gap::icon_text);
  lv_obj_set_style_min_width(chip, size(Size::touch), 0);
  lv_obj_set_height(chip, size(Size::touch));
  lv_obj_set_style_radius(chip, kRadius, 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(chip, kPadHor, 0);
  lv_obj_set_style_opa(chip, LV_OPA_70, LV_STATE_PRESSED);

  ui_kit::icon(chip, icon, Role::caption);
  text(chip, Role::caption, word);
  show_state(chip, is_on);

  auto* state = new bool(is_on);
  internal::on_event(chip, LV_EVENT_DELETE, [state](lv_event_t*) { delete state; });
  internal::set_on_tap(chip, [chip, state, on_change = std::move(on_change)] {
    *state = !*state;
    show_state(chip, *state);
    if (on_change) on_change(*state);
  });
  return chip;
}

}  // namespace ui_kit
