// The Brightness, Auto-dim and Sleep pages: see display/ui/screen_pages.h. The light follow page:
// light_follow_page.cpp; Wake on presence: wake_on_presence_page.cpp.
#include "display/ui/screen_pages.h"

#include <array>
#include <string>
#include <utility>

#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace display::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

constexpr uint32_t kWheelRows = 3;  // the two times side by side, with the line under them

// A row of a page's list with its name in body (DESIGN-LANGUAGE "Settings rows": the name 16 px, its value at the
// right), returning the name.
lv_obj_t* set_body_name(lv_obj_t* row, const std::string& label) {
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(row), Role::body, label);
  lv_obj_set_width(name, LV_PCT(100));
  return name;
}

// A stepper row: the name, and − value + at the right.
lv_obj_t* add_step_row(lv_obj_t* list, const ScreenStepRow& step, lv_obj_t** name) {
  lv_obj_t* row = ui_kit::add_list_row(list, {step.label, {}}, {}, false, {});
  ui_kit::tags::tag(row, ui_kit::tags::get_tag(row)->kind).is_whole = true;
  *name = set_body_name(row, step.label);
  if (!step.is_enabled) ui_kit::set_tone(*name, Tone::quiet);
  return ui_kit::make_stepper(ui_kit::add_row_value(row), {.value = step.value,
                                                           .unit = {},
                                                           .can_less = step.is_enabled && step.can_less,
                                                           .can_more = step.is_enabled && step.can_more,
                                                           .on_less = step.on_less,
                                                           .on_more = step.on_more,
                                                           .is_wide = true,
                                                           .value_role = Role::body});
}

lv_obj_t* add_switch(lv_obj_t* list, const std::string& label, bool is_on, std::function<void(bool)> on_change,
                     lv_obj_t** name) {
  lv_obj_t* row = ui_kit::add_switch_row(list, {label, {}}, is_on, std::move(on_change));
  *name = set_body_name(row, label);
  return row;
}

// The line under a page's rows: dim, or warn; hidden while it says nothing.
lv_obj_t* add_note(lv_obj_t* column, const ScreenNote& note) {
  lv_obj_t* label = ui_kit::paragraph(column, Role::body, note.text, note.is_warn ? Tone::warn : Tone::quiet);
  ui_kit::set_gap_before(label, Gap::under_header);
  if (note.text.empty()) lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  return label;
}

void update_note(lv_obj_t* label, const ScreenNote& note) {
  if (note.text.empty()) {
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  ui_kit::set_text(label, note.text);
  ui_kit::set_tone(label, note.is_warn ? Tone::warn : Tone::quiet);
  lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
}

std::array<ui_kit::TextPart, 2> make_readout_parts(std::string_view level_text, std::string_view unit) {
  return {ui_kit::TextPart{std::string(level_text)},
          ui_kit::TextPart{" " + std::string(unit), Tone::quiet, Role::body}};
}

}  // namespace

BrightnessPage open_brightness_page(const BrightnessView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  BrightnessPage page{.screen = made.screen};
  ui_kit::text(made.column, Role::label, view.level_label);
  const auto parts = make_readout_parts(std::to_string(view.level_pct), view.unit);
  page.readout = ui_kit::text_line(made.column, Role::readout, parts);
  ui_kit::set_gap_before(page.readout, Gap::tight);
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  ui_kit::set_gap_before(list, Gap::between_cards);
  page.slider_row = ui_kit::add_slider_row(list, view.level_pct, view.min_pct, view.max_pct, view.on_slide, nullptr,
                                           nullptr, view.on_release);
  // The track from the list's left edge to its right one, over the two ends' figures under it.
  lv_obj_set_style_pad_left(page.slider_row, 0, 0);
  lv_obj_set_style_pad_right(page.slider_row, 0, 0);
  // The slider's two ends under it, at the list's edges.
  lv_obj_t* ends = ui_kit::line(made.column, Gap::in_line);
  lv_obj_set_width(ends, LV_PCT(100));
  lv_obj_set_flex_align(ends, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::set_gap_before(ends, Gap::tight);
  ui_kit::text(ends, Role::label, view.min_text);
  ui_kit::text(ends, Role::label, view.max_text);
  if (view.has_light_follow) {  // Light follow: the light's name or Off, opening the light follow page
    lv_obj_t* follow_list = ui_kit::make_grouped_list(made.column);
    ui_kit::set_gap_before(follow_list, Gap::between_cards);
    lv_obj_t* row = ui_kit::add_list_row(follow_list, {view.light_follow_label, {}}, view.light_follow_value, true,
                                         view.on_light_follow);
    set_body_name(row, view.light_follow_label);
  }
  lv_screen_load(page.screen);
  return page;
}

void update_brightness_readout(const BrightnessPage& page, std::string_view level_text, std::string_view unit) {
  const auto parts = make_readout_parts(level_text, unit);
  ui_kit::update_text_line(page.readout, parts);
}

AutoDimPage open_auto_dim_page(const AutoDimView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  AutoDimPage page{.screen = made.screen};
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  lv_obj_t* after_name = nullptr;
  page.after_stepper = add_step_row(list, view.after, &after_name);
  page.by_stepper = add_step_row(list, view.by, &page.by_name);
  page.only_row =
      add_switch(list, view.sleep_hours_only_label, view.is_sleep_hours_only, view.on_sleep_hours_only, &page.only_name);
  page.note = add_note(made.column, view.note);
  update_auto_dim_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_auto_dim_page(const AutoDimPage& page, const AutoDimView& view) {
  ui_kit::update_stepper(page.after_stepper, view.after.value, view.after.can_less, view.after.can_more);
  ui_kit::update_stepper(page.by_stepper, view.by.value, view.by.is_enabled && view.by.can_less,
                         view.by.is_enabled && view.by.can_more);
  ui_kit::set_tone(page.by_name, view.by.is_enabled ? Tone::normal : Tone::quiet);
  ui_kit::set_switch_row_enabled(page.only_row, view.is_sleep_hours_only_enabled);
  ui_kit::set_tone(page.only_name, view.is_sleep_hours_only_enabled ? Tone::normal : Tone::quiet);
  update_note(page.note, view.note);
}

SleepPage open_sleep_page(const SleepView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  SleepPage page{.screen = made.screen};
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  lv_obj_t* switch_name = nullptr;
  add_switch(list, view.switch_label, view.is_on, view.on_switch, &switch_name);
  // OFF FROM and TO side by side, each its label over its wheels.
  lv_obj_t* ends = ui_kit::line(made.column, Gap::columns);
  lv_obj_set_width(ends, LV_PCT(100));
  lv_obj_set_flex_align(ends, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  ui_kit::set_gap_before(ends, Gap::between_cards);
  const std::array<std::pair<const std::string*, int32_t>, 2> times{{{&view.off_label, view.off_minute},
                                                                     {&view.to_label, view.on_minute}}};
  const std::array<std::function<void(int32_t)>, 2> on_changes{view.on_off_minute, view.on_on_minute};
  for (size_t index = 0; index < times.size(); ++index) {
    // Each half of the width: the label on the content's edge, the band under it from edge to edge.
    lv_obj_t* end = ui_kit::stack(ends, Gap::tight);
    lv_obj_set_width(end, 0);
    lv_obj_set_flex_grow(end, 1);
    page.time_labels[index] = ui_kit::text(end, Role::label, *times[index].first);
    lv_obj_t* picker = ui_kit::make_time_picker(end, times[index].second, kWheelRows, on_changes[index]);
    lv_obj_set_width(picker, LV_PCT(100));
    lv_obj_set_style_pad_left(picker, 0, 0);
    lv_obj_set_style_pad_right(picker, 0, 0);
    lv_obj_set_flex_align(picker, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    page.pickers[index] = picker;
  }
  page.note = add_note(made.column, view.note);
  // Stay on while someone is there, under the line (Sleep.dc.html): only with a presence sensor.
  page.stay_on_list = ui_kit::make_grouped_list(made.column);
  ui_kit::set_gap_before(page.stay_on_list, Gap::under_header);
  lv_obj_t* stay_on_name = nullptr;
  add_switch(page.stay_on_list, view.stay_on_label, view.is_stay_on, view.on_stay_on, &stay_on_name);
  update_sleep_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

// While the schedule is off the times have no effect: faded, as Auto-dim's rows under Never, and still turnable.
void update_sleep_page(const SleepPage& page, const SleepView& view) {
  for (size_t index = 0; index < page.pickers.size(); ++index) {
    lv_obj_set_style_opa(page.pickers[index], view.is_on ? LV_OPA_COVER : LV_OPA_40, 0);
    ui_kit::set_tone(page.time_labels[index], view.is_on ? Tone::normal : Tone::quiet);
  }
  update_note(page.note, view.note);
  if (view.has_stay_on) {
    lv_obj_remove_flag(page.stay_on_list, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(page.stay_on_list, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace display::ui
