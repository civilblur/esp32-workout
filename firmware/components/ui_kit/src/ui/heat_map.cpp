// make_heat_map, get_heat_map_month_lefts: one object that draws every square (DESIGN-LANGUAGE "Heat map"), its
// labels as children.
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSquarePx = 10;
constexpr int32_t kSquareGapPx = kSpace4;
constexpr int32_t kPitchPx = kSquarePx + kSquareGapPx;
constexpr int32_t kGroupGapPx = kSpace24;
constexpr int32_t kRowLabelPx = kSpace24;      // the row labels' column
constexpr int32_t kLabelGapPx = kSpace8;       // between that column and the first square
constexpr int32_t kGridTopPx = 16 + kSpace4;   // the month labels' line box, then 4
constexpr int32_t kGridPx = 7 * kPitchPx - kSquareGapPx;
constexpr int32_t kMarkGapPx = kSpace4;        // a week's last square to its line
constexpr int32_t kMarkPx = kSpace2;
constexpr int32_t kHeightPx = kGridTopPx + kGridPx + kMarkGapPx + kMarkPx;

// The text colour at percent on the background, precomputed: the panel has no alpha. In light both are greys, and the
// blend stays grey on the panel: RGB565's six green bits are matched to its five red (cut off, 8 % looked pink).
lv_color_t blend(int32_t percent) {
  lv_color_t color = lv_color_mix(kColorLabel, kColorBackground, static_cast<uint8_t>(percent * LV_OPA_COVER / 100));
  if (get_appearance() == Appearance::light) {
    const int32_t green = ((color.red >> 3) * 63 + 15) / 31;
    color.green = static_cast<uint8_t>((green << 2) | (green >> 4));
  }
  return color;
}

// Where each group starts, from the object's left edge.
int32_t get_group_width(const HeatGroup& group) {
  const auto count = static_cast<int32_t>(group.columns.size());
  return count == 0 ? 0 : count * kPitchPx - kSquareGapPx;
}

void fill(lv_layer_t* layer, int32_t x, int32_t y, int32_t width, int32_t height, lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  const lv_area_t area{x, y, x + width - 1, y + height - 1};
  lv_draw_rect(layer, &dsc, &area);
}

void draw(const HeatMapSpec& spec, lv_event_t* e) {
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t at;
  lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_current_target(e)), &at);
  const bool is_dark = get_appearance() == Appearance::dark;
  const lv_color_t past = blend(is_dark ? 50 : 78);
  const lv_color_t empty = blend(is_dark ? 12 : 8);
  int32_t x = at.x1 + kRowLabelPx + kLabelGapPx;
  for (const HeatGroup& group : spec.groups) {
    for (size_t index = 0; index < group.columns.size(); ++index) {
      const HeatColumn& column = group.columns[index];
      const int32_t left = x + static_cast<int32_t>(index) * kPitchPx;
      int32_t top = at.y1 + kGridTopPx;
      for (const HeatCell cell : column.cells) {
        if (cell != HeatCell::future) {
          const lv_color_t color = cell == HeatCell::current ? kColorAccent : (cell == HeatCell::past ? past : empty);
          fill(layer, left, top, kSquarePx, kSquarePx, color);
        }
        top += kPitchPx;
      }
      if (column.is_fulfilled) {
        fill(layer, left, at.y1 + kGridTopPx + kGridPx + kMarkGapPx, kSquarePx, kMarkPx, kColorAccent);
      }
    }
    x += get_group_width(group) + kGroupGapPx;
  }
}

void add_label(lv_obj_t* map, const std::string& words, int32_t x, int32_t y) {
  if (words.empty()) return;
  lv_obj_set_pos(text(map, Role::label, words), x, y);
}

// How far the map reaches: its squares, or a month label past its group's last square.
int32_t get_reach(const HeatMapSpec& spec) {
  int32_t x = kRowLabelPx + kLabelGapPx;
  int32_t reach = x;
  for (const HeatGroup& group : spec.groups) {
    const int32_t label = group.label.empty() ? 0 : text_width(Role::label, group.label);
    reach = std::max(reach, x + std::max(get_group_width(group), label));
    x += get_group_width(group) + kGroupGapPx;
  }
  return reach;
}

// The spec with its oldest weeks left out until it fits max_width (a month left with no week goes too, and so does a
// month left narrower than its name).
HeatMapSpec fit_weeks(HeatMapSpec spec) {
  while (spec.max_width > 0 && !spec.groups.empty() && get_reach(spec) > spec.max_width) {
    auto& columns = spec.groups.front().columns;
    if (!columns.empty()) columns.erase(columns.begin());
    if (columns.empty()) spec.groups.erase(spec.groups.begin());
  }
  // A month cut down to a week or two is narrower than its name: an unnamed stray column, so it goes whole.
  if (spec.max_width > 0 && spec.groups.size() > 1) {
    const HeatGroup& first = spec.groups.front();
    if (text_width(Role::label, first.label) > get_group_width(first)) spec.groups.erase(spec.groups.begin());
  }
  return spec;
}

}  // namespace

std::vector<int32_t> get_heat_map_month_lefts(const HeatMapSpec& whole) {
  std::vector<int32_t> lefts;
  int32_t x = kRowLabelPx + kLabelGapPx;
  for (const HeatGroup& group : fit_weeks(whole).groups) {
    lefts.push_back(x);
    x += get_group_width(group) + kGroupGapPx;
  }
  return lefts;
}

lv_obj_t* make_heat_map(lv_obj_t* parent, const HeatMapSpec& whole) {
  const HeatMapSpec spec = fit_weeks(whole);
  lv_obj_t* map = internal::make_box(parent);
  tags::tag(map, tags::Kind::widget);
  int32_t width = kRowLabelPx + kLabelGapPx;
  for (const HeatGroup& group : spec.groups) {
    add_label(map, group.label, width, 0);
    width += get_group_width(group) + kGroupGapPx;
  }
  if (!spec.groups.empty()) width -= kGroupGapPx;
  lv_obj_set_size(map, width, kHeightPx);
  for (size_t row = 0; row < spec.row_labels.size(); ++row) {
    // The label's line box centred on its square.
    const int32_t y = kGridTopPx + static_cast<int32_t>(row) * kPitchPx + (kSquarePx - line_box(Role::label)) / 2;
    add_label(map, spec.row_labels[row], 0, y);
  }
  auto stored = std::make_shared<HeatMapSpec>(spec);
  internal::on_event(map, LV_EVENT_DRAW_MAIN, [stored](lv_event_t* e) { draw(*stored, e); });
  return map;
}

}  // namespace ui_kit
