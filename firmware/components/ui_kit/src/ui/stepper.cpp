// make_stepper: - value unit +, the buttons on the 44 px grid; a long press repeats.
#include <array>
#include <memory>
#include <string>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr uint32_t kRepeatMs = 150;
// A Size::control button is touched over kMinTouchPx: this much beyond each of its edges. LVGL looks for a child only
// inside its parent, so the stepper is kMinTouchPx tall and has this much at its sides.
int32_t get_touch_extra() { return (kMinTouchPx - size(Size::control)) / 2; }

struct Stepper {
  lv_obj_t* value = nullptr;  // the text_line
  std::array<lv_obj_t*, 2> buttons{};
  std::string unit;
  Role value_role = Role::title;
  lv_timer_t* repeat = nullptr;  // runs while a button is held past its long press
  std::function<void()> step;    // the held button's

  void stop() {
    if (repeat != nullptr) lv_timer_delete(repeat);
    repeat = nullptr;
  }
};

std::array<TextPart, 2> get_value_parts(const Stepper& stepper, std::string_view value) {
  return {TextPart{std::string(value)},
          TextPart{stepper.unit.empty() ? std::string() : " " + stepper.unit, Tone::quiet, Role::body}};
}

void on_repeat(lv_timer_t* timer) {
  // A copy: the step may delete the stepper (a rebuilt screen).
  const std::function<void()> step = static_cast<Stepper*>(lv_timer_get_user_data(timer))->step;
  step();
}

lv_obj_t* make_step_button(lv_obj_t* parent, const char* glyph, const std::shared_ptr<Stepper>& stepper,
                           std::function<void()> on_step) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, size(Size::control), size(Size::control));
  lv_obj_set_ext_click_area(button, get_touch_extra());
  lv_obj_set_style_border_width(button, kSeparatorPx, 0);
  lv_obj_set_style_bg_color(button, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(button, LV_OBJ_FLAG_PRESS_LOCK);  // a finger sliding off stops the repeat
  tags::tag(button, tags::Kind::widget).is_centred = true;
  internal::make_medium_icon(button, glyph, kColorLabel);

  if (!on_step) return button;
  // Not set_on_tap: the release of a long press must not step once more.
  internal::on_event(button, LV_EVENT_SHORT_CLICKED, [button, on_step](lv_event_t*) {
    if (lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE)) on_step();  // not one disabled under the finger
  });
  internal::on_event(button, LV_EVENT_LONG_PRESSED, [stepper, on_step](lv_event_t*) {
    stepper->stop();
    stepper->step = on_step;
    stepper->repeat = lv_timer_create(on_repeat, kRepeatMs, stepper.get());
    const std::function<void()> step = on_step;
    step();
  });
  for (const lv_event_code_t code : {LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST, LV_EVENT_DELETE}) {
    internal::on_event(button, code, [stepper](lv_event_t*) { stepper->stop(); });
  }
  return button;
}

void set_step_enabled(Stepper& stepper, lv_obj_t* button, bool is_enabled) {
  const lv_color_t outline = is_enabled ? kColorSeparator : kColorOff;
  lv_obj_set_style_border_color(button, outline, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(button, 0), is_enabled ? kColorLabel : kColorOff, 0);
  if (is_enabled) {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    return;
  }
  if (lv_obj_has_state(button, LV_STATE_PRESSED)) stepper.stop();  // the end reached under the finger
  lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_state(button, LV_STATE_PRESSED);
}

}  // namespace

lv_obj_t* make_stepper(lv_obj_t* parent, const StepperSpec& spec) {
  auto stepper = std::make_shared<Stepper>();
  stepper->unit = spec.unit;
  stepper->value_role = spec.value_role;

  lv_obj_t* row = internal::make_box(parent);
  lv_obj_set_height(row, kMinTouchPx);
  lv_obj_set_style_pad_hor(row, get_touch_extra(), 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, spec.is_wide ? kSpace4 : kSpace8, 0);
  tags::tag(row, tags::Kind::widget).is_whole = true;  // gaps are to its edges, the touch area's
  lv_obj_set_user_data(row, stepper.get());  // update_stepper's; the delete handler below owns it
  internal::on_event(row, LV_EVENT_DELETE, [stepper](lv_event_t*) { stepper->stop(); });

  stepper->buttons[0] = make_step_button(row, kIconRemove, stepper, spec.on_less);
  lv_obj_t* column = internal::make_box(row);
  lv_obj_set_size(column, size(spec.is_wide ? Size::stepper_value_wide : Size::stepper_value), size(Size::control));
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(column, tags::Kind::widget);
  const std::array<TextPart, 2> parts = get_value_parts(*stepper, spec.value);
  stepper->value = text_line(column, spec.value_role, parts);
  stepper->buttons[1] = make_step_button(row, kIconAdd, stepper, spec.on_more);

  set_step_enabled(*stepper, stepper->buttons[0], spec.can_less);
  set_step_enabled(*stepper, stepper->buttons[1], spec.can_more);
  return row;
}

void update_stepper(lv_obj_t* row, std::string_view value, bool can_less, bool can_more) {
  auto& stepper = *static_cast<Stepper*>(lv_obj_get_user_data(row));
  const std::array<TextPart, 2> parts = get_value_parts(stepper, value);
  update_text_line(stepper.value, parts);
  set_step_enabled(stepper, stepper.buttons[0], can_less);
  set_step_enabled(stepper, stepper.buttons[1], can_more);
}

}  // namespace ui_kit
