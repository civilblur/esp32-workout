// make_minute_picker, make_time_picker, make_option_picker, make_wheels: iOS wheels with one selection band behind the middle row.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "ui_kit/fonts.h"
#include "ui_kit/time_wheel.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr uint32_t kVisibleRows = 5;
constexpr int32_t kRowSpacePx = kSpace12;
constexpr int32_t kWheelWidth = 88;
constexpr int32_t kMinutesPerHour = 60;
constexpr int32_t kHoursPerDay = 24;
const lv_font_t* const kWheelFont = &font_title2;  // a wheel's rows: the heading size

// The picker: a band the height of one row, centred, behind the wheels added to it (wheels_width wide in all).
lv_obj_t* make_picker_frame(lv_obj_t* parent, int32_t wheels_width) {
  lv_obj_t* picker = internal::make_box(parent);
  lv_obj_set_width(picker, wheels_width + 2 * gap(Gap::in_line));
  lv_obj_set_flex_flow(picker, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_hor(picker, gap(Gap::in_line), 0);
  tags::tag(picker, tags::Kind::widget);
  lv_obj_t* band = internal::make_box(picker);
  lv_obj_add_flag(band, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(band, LV_PCT(100), kWheelFont->line_height + kRowSpacePx);
  tags::tag(band, tags::Kind::widget);
  lv_obj_set_style_radius(band, kSmallRadius, 0);
  lv_obj_set_style_bg_color(band, kColorPressed, 0);
  lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
  lv_obj_align(band, LV_ALIGN_CENTER, 0, 0);
  return picker;
}

lv_obj_t* add_wheel(lv_obj_t* picker, const std::string& options, lv_roller_mode_t mode, uint32_t selected,
                    int32_t width = kWheelWidth, uint32_t visible_rows = kVisibleRows) {
  lv_obj_t* wheel = lv_roller_create(picker);
  lv_obj_remove_style_all(wheel);
  lv_obj_set_width(wheel, width);
  lv_obj_set_style_text_font(wheel, kWheelFont, 0);  // the roller sets its own row spacing below
  lv_obj_set_style_text_color(wheel, kColorSecondaryLabel, 0);
  lv_obj_set_style_text_align(wheel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_line_space(wheel, kRowSpacePx, 0);
  lv_obj_set_style_anim_duration(wheel, 200, 0);
  lv_obj_set_style_text_color(wheel, kColorLabel, LV_PART_SELECTED);
  lv_roller_set_options(wheel, options.c_str(), mode);
  lv_roller_set_visible_row_count(wheel, visible_rows);
  lv_roller_set_selected(wheel, selected, LV_ANIM_OFF);
  return wheel;
}

std::string make_number_options(int32_t first, int32_t last, int32_t step, bool is_two_digits) {
  std::string options;
  char number[12];
  for (int32_t value = first; value <= last; value += step) {
    std::snprintf(number, sizeof number, is_two_digits ? "%02d" : "%d", static_cast<int>(value));
    if (!options.empty()) options += '\n';
    options += number;
  }
  return options;
}

lv_obj_t* get_wheel(lv_obj_t* picker, int32_t index) { return lv_obj_get_child(picker, index + 1); }  // 0 is the band

}  // namespace

lv_obj_t* make_minute_picker(lv_obj_t* parent, int32_t minutes, int32_t max_minutes,
                             std::function<void(int32_t)> on_change) {
  lv_obj_t* picker = make_picker_frame(parent, kWheelWidth);
  const int32_t clamped = minutes < 0 ? 0 : (minutes > max_minutes ? max_minutes : minutes);
  lv_obj_t* wheel = add_wheel(picker, make_number_options(0, max_minutes, 1, false), LV_ROLLER_MODE_NORMAL,
                              static_cast<uint32_t>(clamped));
  if (on_change) {
    internal::on_event(wheel, LV_EVENT_VALUE_CHANGED,
                       [on_change, picker](lv_event_t*) { on_change(get_minute_picker_value(picker)); });
  }
  return picker;
}

int32_t get_minute_picker_value(lv_obj_t* picker) {
  return static_cast<int32_t>(lv_roller_get_selected(get_wheel(picker, 0)));
}

lv_obj_t* make_time_picker(lv_obj_t* parent, int32_t minute_of_day, uint32_t visible_rows,
                           std::function<void(int32_t)> on_change) {
  const TimeWheelRows rows = to_time_wheel_rows(minute_of_day);  // every minute a row: never rounded
  lv_obj_t* picker = make_picker_frame(parent, 2 * kWheelWidth);
  lv_obj_t* hours = add_wheel(picker, make_number_options(0, kHoursPerDay - 1, 1, true), LV_ROLLER_MODE_INFINITE,
                              static_cast<uint32_t>(rows.hour), kWheelWidth, visible_rows);
  lv_obj_t* minutes =
      add_wheel(picker, make_number_options(0, kMinutesPerHour - kTimeWheelMinuteStep, kTimeWheelMinuteStep, true),
                LV_ROLLER_MODE_INFINITE, static_cast<uint32_t>(rows.minute), kWheelWidth, visible_rows);
  if (on_change) {
    for (lv_obj_t* wheel : {hours, minutes}) {
      internal::on_event(wheel, LV_EVENT_VALUE_CHANGED,
                         [on_change, picker](lv_event_t*) { on_change(get_time_picker_minute_of_day(picker)); });
    }
  }
  return picker;
}

int32_t get_time_picker_minute_of_day(lv_obj_t* picker) {
  return from_time_wheel_rows({static_cast<int32_t>(lv_roller_get_selected(get_wheel(picker, 0))),
                               static_cast<int32_t>(lv_roller_get_selected(get_wheel(picker, 1)))});
}

lv_obj_t* make_option_picker(lv_obj_t* parent, std::span<const std::string> options, int32_t selected,
                             int32_t width_px, std::function<void(int32_t)> on_change) {
  // width_px, or wider when an option would not fit in it ("Wednesday 30 December", English 2026-12-14): never cut.
  int32_t widest = 0;
  for (const std::string& option : options) {
    widest = std::max(widest, lv_text_get_width(option.c_str(), static_cast<uint32_t>(option.size()), kWheelFont, 0));
  }
  const int32_t wheel_width = std::max(width_px - 2 * gap(Gap::in_line), widest);
  lv_obj_t* picker = make_picker_frame(parent, wheel_width);
  std::string joined;
  for (const std::string& option : options) {
    if (!joined.empty()) joined += '\n';
    joined += option;
  }
  const int32_t last = static_cast<int32_t>(options.size()) - 1;
  const int32_t clamped = selected < 0 ? 0 : (selected > last ? last : selected);
  lv_obj_t* wheel = add_wheel(picker, joined, LV_ROLLER_MODE_NORMAL, static_cast<uint32_t>(clamped < 0 ? 0 : clamped),
                              wheel_width);
  if (on_change) {
    internal::on_event(wheel, LV_EVENT_VALUE_CHANGED,
                       [on_change, wheel](lv_event_t*) { on_change(static_cast<int32_t>(lv_roller_get_selected(wheel))); });
  }
  return picker;
}

lv_obj_t* make_wheels(lv_obj_t* parent, std::span<const WheelColumn> columns, uint32_t visible_rows,
                      std::function<void(int32_t column)> on_change) {
  std::vector<int32_t> widths;
  int32_t total = 0;
  for (const WheelColumn& column : columns) {
    int32_t widest = 0;
    for (const std::string& option : column.options) {
      widest = std::max(widest, lv_text_get_width(option.c_str(), static_cast<uint32_t>(option.size()),
                                                  kWheelFont, 0));
    }
    widths.push_back(widest + 2 * inset(Inset::screen));
    total += widths.back();
  }
  lv_obj_t* picker = make_picker_frame(parent, total);
  for (size_t index = 0; index < columns.size(); ++index) {
    std::string joined;
    for (const std::string& option : columns[index].options) {
      if (!joined.empty()) joined += '\n';
      joined += option;
    }
    const int32_t last = static_cast<int32_t>(columns[index].options.size()) - 1;
    const int32_t selected = std::clamp<int32_t>(columns[index].selected, 0, std::max<int32_t>(last, 0));
    lv_obj_t* wheel =
        add_wheel(picker, joined, LV_ROLLER_MODE_NORMAL, static_cast<uint32_t>(selected), widths[index], visible_rows);
    if (on_change) {
      internal::on_event(wheel, LV_EVENT_VALUE_CHANGED,
                         [on_change, column = static_cast<int32_t>(index)](lv_event_t*) { on_change(column); });
    }
  }
  return picker;
}

void set_wheel_selected(lv_obj_t* wheels, int32_t column, int32_t selected) {
  lv_roller_set_selected(get_wheel(wheels, column), static_cast<uint32_t>(selected < 0 ? 0 : selected), LV_ANIM_ON);
}

int32_t get_wheel_selected(lv_obj_t* wheels, int32_t column) {
  return static_cast<int32_t>(lv_roller_get_selected(get_wheel(wheels, column)));
}

}  // namespace ui_kit
