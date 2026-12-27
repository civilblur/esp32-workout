// The light follow page: see display/ui/light_follow_page.h.
#include "display/ui/light_follow_page.h"

#include <algorithm>
#include <array>
#include <string>

#include "ui_kit/text_case.h"
#include "ui_kit/widgets.h"

namespace display::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

ui_kit::SliderColumn to_column(const LightFollowSlider& slider) {
  return {.label = slider.label,
          .value = slider.value,
          .min = slider.min,
          .max = slider.max,
          .value_text = slider.value_text,
          .on_change = slider.on_slide,
          .on_release = slider.on_release};
}

// A readout's number and its unit after it in body, as the Brightness page's. The readout's font draws figures and
// capitals only: a word (Off, On) shows in capitals, one with other letters (the "–" of no level yet) in Role::title.
std::array<ui_kit::TextPart, 2> make_parts(const std::string& value, const std::string& unit, Tone tone) {
  const bool is_figure = std::ranges::all_of(value, [](char c) { return c >= '0' && c <= '9'; });
  const bool is_word = !is_figure && std::ranges::all_of(value, [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
  });
  ui_kit::TextPart shown{value, tone};
  if (is_word) shown.text = ui_kit::to_upper_latin1(value);
  if (!is_figure && !is_word) shown.role = Role::title;
  return {shown, ui_kit::TextPart{unit.empty() ? std::string() : " " + unit, Tone::quiet, Role::body}};
}

// One side of the readout: its label over its number.
lv_obj_t* add_readout_side(lv_obj_t* parent, const std::string& label, const std::string& value,
                           const std::string& unit, Tone tone) {
  lv_obj_t* side = ui_kit::stack(parent, Gap::tight);
  lv_obj_set_width(side, LV_SIZE_CONTENT);
  ui_kit::text(side, Role::label, label);
  const auto parts = make_parts(value, unit, tone);
  return ui_kit::text_line(side, Role::readout, parts);
}

}  // namespace

LightFollowPage open_light_follow_page(const LightFollowView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  LightFollowPage page{.screen = made.screen};
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  page.light_row = ui_kit::add_labelled_row(list, view.light_label, view.light_name, view.on_light);
  const std::array<ui_kit::SliderColumn, 1> max_columns{to_column(view.reference_max)};
  page.reference_max_row = ui_kit::add_slider_columns_row(list, max_columns);
  const std::array<ui_kit::SliderColumn, 2> range_columns{to_column(view.floor), to_column(view.ceiling)};
  page.range_row = ui_kit::add_slider_columns_row(list, range_columns);
  page.light_off_row =
      ui_kit::add_switch_row(list, {view.light_off_label, {}}, view.is_light_off_screen_off, view.on_light_off);
  ui_kit::set_row_body_lines(page.light_off_row, view.light_off_label, view.light_off_detail);

  for (lv_obj_t*& note : page.notes) {
    note = ui_kit::paragraph(made.column, Role::body, {}, Tone::quiet);
    ui_kit::set_gap_before(note, Gap::under_header);
  }

  // The panel: the readout (and DAY / NIGHT) beside the chart; a kept line over its bottom.
  page.panel = ui_kit::make_cut_frame(made.column);
  ui_kit::set_gap_before(page.panel, Gap::in_group);
  lv_obj_t* top = ui_kit::line(page.panel, Gap::in_group);
  lv_obj_set_width(top, LV_PCT(100));
  // As tall with the chart hidden (a light that is only on or off): the panel keeps its height, so the kept line pinned
  // over its bottom never covers the readout.
  lv_obj_set_style_min_height(top, ui_kit::kFollowChartHeightPx, 0);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* left = ui_kit::stack(top, Gap::tight);
  lv_obj_set_width(left, 0);
  lv_obj_set_flex_grow(left, 1);
  lv_obj_t* readout = ui_kit::line(left, Gap::in_line);
  lv_obj_set_flex_align(readout, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  const LightFollowReadout& numbers = view.readout;
  page.light_readout = add_readout_side(readout, numbers.light_label, numbers.light_value, numbers.light_unit,
                                        numbers.is_light_dimmed ? Tone::quiet : Tone::normal);
  ui_kit::make_arrow(readout, Role::readout);
  page.screen_readout =
      add_readout_side(readout, numbers.screen_label, numbers.screen_value, numbers.screen_unit, Tone::accent);
  page.sun = ui_kit::text(left, Role::label, view.sun_text);
  page.chart = ui_kit::make_follow_chart(top, view.chart);
  page.kept = ui_kit::text_cut(page.panel, Role::body, view.kept_text, Tone::warn);
  ui_kit::pin_to_bottom(page.kept);

  update_light_follow_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_light_follow_page(const LightFollowPage& page, const LightFollowView& view) {
  const bool is_following = view.state == LightFollowState::following;
  ui_kit::set_labelled_row_value(page.light_row, view.light_name);
  set_shown(page.reference_max_row, is_following && view.is_dimmable);
  set_shown(page.range_row, is_following);
  set_shown(page.light_off_row, is_following);
  set_shown(page.panel, is_following);
  ui_kit::set_slider_column(page.reference_max_row, 0, view.reference_max.value, view.reference_max.value_text);
  ui_kit::set_slider_column(page.range_row, 0, view.floor.value, view.floor.value_text);
  ui_kit::set_slider_column(page.range_row, 1, view.ceiling.value, view.ceiling.value_text);

  for (size_t index = 0; index < std::size(page.notes); ++index) {
    const bool has_note = index < view.notes.size();
    if (has_note) {
      ui_kit::set_text(page.notes[index], view.notes[index].text);
      ui_kit::set_tone(page.notes[index], view.notes[index].is_warn ? Tone::warn : Tone::quiet);
    }
    set_shown(page.notes[index], has_note && !is_following);
  }

  const LightFollowReadout& numbers = view.readout;
  const auto light_parts =
      make_parts(numbers.light_value, numbers.light_unit, numbers.is_light_dimmed ? Tone::quiet : Tone::normal);
  ui_kit::update_text_line(page.light_readout, light_parts);
  const auto screen_parts = make_parts(numbers.screen_value, numbers.screen_unit, Tone::accent);
  ui_kit::update_text_line(page.screen_readout, screen_parts);
  ui_kit::set_text(page.sun, view.sun_text);
  set_shown(page.sun, !view.sun_text.empty());
  ui_kit::update_follow_chart(page.chart, view.chart);
  set_shown(page.chart, view.is_dimmable);
  ui_kit::set_text(page.kept, view.kept_text);
  set_shown(page.kept, !view.kept_text.empty());
}

}  // namespace display::ui
