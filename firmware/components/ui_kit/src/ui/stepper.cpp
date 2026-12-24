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
  Role shown_role = Role::title;  // the value's on show (get_value_role)
  int32_t value_room = 0;         // what the value and its unit may take
  lv_timer_t* repeat = nullptr;  // runs while a button is held past its long press
  std::function<void()> step;    // the held button's

  void stop() {
    if (repeat != nullptr) lv_timer_delete(repeat);
    repeat = nullptr;
  }
};

constexpr int32_t kValueClearPx = kSpace2;  // at least this between the value and a button

std::string get_unit_text(const Stepper& stepper) { return stepper.unit.empty() ? std::string() : " " + stepper.unit; }

// The stepper's own role; for a figure too long to stand between the buttons ("52.75 kg") the next smaller one that
// fits.
Role get_value_role(const Stepper& stepper, std::string_view value) {
  const int32_t room = stepper.value_room - text_width(Role::body, get_unit_text(stepper));
  Role role = stepper.value_role;
  for (const Role smaller : {Role::item, Role::body}) {
    if (text_width(role, value) <= room) break;
    role = smaller;
  }
  return role;
}

std::array<TextPart, 2> get_value_parts(const Stepper& stepper, std::string_view value) {
  return {TextPart{std::string(value)}, TextPart{get_unit_text(stepper), Tone::quiet, Role::body}};
}

void set_value(Stepper& stepper, lv_obj_t* column, std::string_view value) {
  const Role role = get_value_role(stepper, value);
  const std::array<TextPart, 2> parts = get_value_parts(stepper, value);
  if (stepper.value != nullptr && role == stepper.shown_role) {
    update_text_line(stepper.value, parts);
    return;
  }
  if (stepper.value != nullptr) lv_obj_delete(stepper.value);
  stepper.shown_role = role;
  stepper.value = text_line(column, role, parts);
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
  const int32_t beside = spec.is_wide ? kSpace4 : kSpace8;
  lv_obj_set_style_pad_column(row, beside, 0);
  tags::tag(row, tags::Kind::widget).is_whole = true;  // gaps are to its edges, the touch area's
  lv_obj_set_user_data(row, stepper.get());  // update_stepper's; the delete handler below owns it
  internal::on_event(row, LV_EVENT_DELETE, [stepper](lv_event_t*) { stepper->stop(); });

  stepper->buttons[0] = make_step_button(row, kIconRemove, stepper, spec.on_less);
  lv_obj_t* column = internal::make_box(row);
  const int32_t width = size(spec.is_wide ? Size::stepper_value_wide : Size::stepper_value);
  lv_obj_set_size(column, width, size(Size::control));
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(column, tags::Kind::widget);
  // A long figure may use the space beside the column, as the mockup's "8.25 kg" does.
  const int32_t over = beside - kValueClearPx;
  stepper->value_room = width + 2 * over;
  lv_obj_add_flag(column, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  internal::on_event(column, LV_EVENT_REFR_EXT_DRAW_SIZE,
                     [over](lv_event_t* e) { lv_event_set_ext_draw_size(e, over); });
  lv_obj_refresh_ext_draw_size(column);
  set_value(*stepper, column, spec.value);
  stepper->buttons[1] = make_step_button(row, kIconAdd, stepper, spec.on_more);

  set_step_enabled(*stepper, stepper->buttons[0], spec.can_less);
  set_step_enabled(*stepper, stepper->buttons[1], spec.can_more);
  return row;
}

void update_stepper(lv_obj_t* row, std::string_view value, bool can_less, bool can_more) {
  auto& stepper = *static_cast<Stepper*>(lv_obj_get_user_data(row));
  set_value(stepper, lv_obj_get_parent(stepper.value), value);
  set_step_enabled(stepper, stepper.buttons[0], can_less);
  set_step_enabled(stepper, stepper.buttons[1], can_more);
}

}  // namespace ui_kit
