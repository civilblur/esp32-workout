// The line chips (GLOSSARY "Line chip"; spec 2026-12-10-resvag-routes-design.md section 5), ported from the approved
// mockup (branch resvag-flat-1, revision 7): a ride is its vehicle mark (the metro's T mark, else its plain glyph) and
// its line's number on the colour of its vehicle type (owner 2026-12-10: "the line's number is enclosed in the color
// box"). The gaps of a route's row are measured between what is drawn, not between the icons' square boxes (owner
// 2026-12-10): every glyph icon in it is trimmed to its ink (ui_kit/ink.h), and the T mark and the chips are filled
// boxes, so their box is their ink.
#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <vector>

#include "ui_kit/icons.h"
#include "ui_kit/ink.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr Role kChipRole = Role::trip_strip;  // the chip's number, the T, the route's icons
constexpr Role kStopRole = Role::quiet;       // the route list's change stops

// The first code point of a UTF-8 string (an icon's glyph is one character).
uint32_t get_first_letter(std::string_view text) {
  const auto byte = [&text](size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(text[i])); };
  if (text.empty()) return 0;
  if (byte(0) < 0x80) return byte(0);
  if (byte(0) < 0xE0 && text.size() >= 2) return ((byte(0) & 0x1F) << 6) | (byte(1) & 0x3F);
  if (byte(0) < 0xF0 && text.size() >= 3) {
    return ((byte(0) & 0x0F) << 12) | ((byte(1) & 0x3F) << 6) | (byte(2) & 0x3F);
  }
  if (text.size() >= 4) {
    return ((byte(0) & 0x07) << 18) | ((byte(1) & 0x3F) << 12) | ((byte(2) & 0x3F) << 6) | (byte(3) & 0x3F);
  }
  return 0;
}

// A make_route_chips item's stop label and what else its item holds, to cut the stop when the item would not fit a
// line of the wrap.
struct StopFit {
  lv_obj_t* label = nullptr;
  int32_t whole_px = 0;  // the stop's whole width
};

// Each stop as wide as it is, or as the wrap's line leaves it beside the rest of its item (cut with "…").
void fit_stops(lv_obj_t* wrap, const std::vector<StopFit>& stops) {
  const int32_t room = lv_obj_get_content_width(wrap);
  if (room <= 0) return;
  for (const StopFit& stop : stops) {
    lv_obj_t* item = lv_obj_get_parent(stop.label);
    const int32_t rest = lv_obj_get_width(item) - lv_obj_get_width(stop.label);
    const int32_t width = std::max<int32_t>(0, std::min<int32_t>(stop.whole_px, room - rest));
    if (lv_obj_get_width(stop.label) != width) lv_obj_set_width(stop.label, width);
  }
}

}  // namespace

lv_obj_t* make_line_chip(lv_obj_t* parent, lv_color_t color, std::string_view number, Tone tone) {
  lv_obj_t* box = line(parent, Gap::paragraph);
  lv_obj_set_style_min_width(box, line_box(kChipRole), 0);
  // Old data (G3): the chip greys with the rest of its card (grey means old data and nothing else, A20).
  lv_obj_set_style_bg_color(box, tone == Tone::old_data ? kColorOldData : color, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, size(Size::line_chip_radius), 0);
  lv_obj_set_style_pad_left(box, gap(Gap::tight), 0);
  lv_obj_set_style_pad_right(box, gap(Gap::tight), 0);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  text(box, kChipRole, number, Tone::on_fill);
  return box;
}

lv_obj_t* make_t_mark(lv_obj_t* parent, Tone tone) {
  lv_obj_t* box = line(parent, Gap::paragraph);
  lv_obj_set_size(box, size(Size::icon), size(Size::icon));
  lv_obj_set_style_bg_color(box, tone == Tone::old_data ? kColorOldData : kColorLabel, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, size(Size::line_chip_radius), 0);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* letter = text(box, kChipRole, "T");
  lv_obj_set_style_text_color(letter, internal::get_backdrop_color(parent), 0);  // the colour behind it: cut out
  // Read again at each draw, so the letter follows a held row's pressed background (a press redraws the row).
  lv_obj_add_flag(letter, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
  lv_obj_add_event_cb(
      letter,
      [](lv_event_t* e) {
        lv_draw_label_dsc_t* label = lv_draw_task_get_label_dsc(lv_event_get_draw_task(e));
        if (label == nullptr) return;
        label->color = internal::get_backdrop_color(lv_obj_get_parent(lv_obj_get_parent(lv_event_get_current_target_obj(e))));
      },
      LV_EVENT_DRAW_TASK_ADDED, nullptr);
  return box;
}

lv_obj_t* make_inked_icon(lv_obj_t* parent, const char* glyph, Role role, Tone tone) {
  lv_obj_t* label = icon(parent, glyph, role, tone);
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  lv_font_glyph_dsc_t dsc{};
  if (!lv_font_get_glyph_dsc(font, &dsc, get_first_letter(glyph), 0) || dsc.box_w == 0) return label;
  const IconTrim trim = get_icon_trim(GlyphInk{.advance = static_cast<int32_t>(dsc.adv_w),
                                               .ofs_x = dsc.ofs_x,
                                               .box_w = static_cast<int32_t>(dsc.box_w),
                                               .ofs_y = dsc.ofs_y,
                                               .box_h = static_cast<int32_t>(dsc.box_h)});
  lv_obj_set_width(label, trim.width);
  lv_obj_set_style_pad_left(label, trim.pad_left, 0);
  return label;
}

lv_obj_t* make_ink_line(lv_obj_t* parent, Size gap_size) {
  lv_obj_t* box = line(parent, Gap::paragraph);
  lv_obj_set_style_pad_column(box, size(gap_size), 0);
  tags::tag(box, tags::Kind::container).gap.reset();
  return box;
}

lv_obj_t* make_ride_mark(lv_obj_t* parent, const RideMark& mark, Tone tone) {
  lv_obj_t* part = make_ink_line(parent, Size::line_chip_icon_gap);
  const Tone label = tone == Tone::old_data ? Tone::old_data : Tone::label;
  if (mark.is_metro) {
    make_t_mark(part, tone);
  } else {
    make_inked_icon(part, mark.glyph != nullptr ? mark.glyph : kIconTransit, kChipRole, label);
  }
  make_line_chip(part, mark.chip_color, mark.number, tone);
  return part;
}

lv_obj_t* make_trip_arrow(lv_obj_t* parent, Tone tone) {
  // The dots and the head, from the quiet line box: Size::icon wide, strokes kSpace2, dots kSpace2 long and Gap::tight
  // apart, the head's arms Gap::tight + kSpace2 (the mockup's revision 6).
  static const int32_t width = size(Size::icon);
  static const int32_t height = line_box(Role::quiet);
  static const int32_t arm = gap(Gap::tight) + kSpace2;
  static const int32_t mid = height / 2;
  static const int32_t tip = width - kSpace2;
  static const std::array<lv_point_precise_t, 2> shaft{{{0, mid}, {tip - kSpace2, mid}}};
  static const std::array<lv_point_precise_t, 3> head{{{tip - arm, mid - arm}, {tip, mid}, {tip - arm, mid + arm}}};
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, width, height);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  const lv_color_t color = text_color(Role::quiet, tone);
  const auto add_stroke = [box, color](const lv_point_precise_t* points, uint32_t count) {
    lv_obj_t* stroke = lv_line_create(box);
    lv_line_set_points(stroke, points, count);
    lv_obj_set_style_line_color(stroke, color, 0);
    lv_obj_set_style_line_width(stroke, kSpace2, 0);
    lv_obj_set_style_line_rounded(stroke, true, 0);
    return stroke;
  };
  lv_obj_t* dots = add_stroke(shaft.data(), shaft.size());
  lv_obj_set_style_line_dash_width(dots, kSpace2, 0);
  lv_obj_set_style_line_dash_gap(dots, gap(Gap::tight), 0);
  add_stroke(head.data(), head.size());
  return box;
}

lv_obj_t* make_route_chips(lv_obj_t* parent, std::span<const RideMark> rides, bool has_walk_out,
                           std::span<const std::string> stops, Tone tone) {
  lv_obj_t* route = wrap(parent, Gap::in_line);  // Gap::in_line between the lines
  lv_obj_set_width(route, LV_PCT(100));
  lv_obj_set_style_pad_column(route, size(Size::route_chevron_gap), 0);
  tags::tag(route, tags::Kind::container).gap.reset();
  std::vector<StopFit> fits;
  for (size_t i = 0; i < rides.size(); ++i) {
    lv_obj_t* item = make_ink_line(route, Size::route_chevron_gap);
    make_ride_mark(item, rides[i], tone);
    if (i < stops.size() && !stops[i].empty()) {
      lv_obj_t* stop = text_cut(item, kStopRole, stops[i]);
      const int32_t whole_px = text_width(kStopRole, stops[i]);
      lv_obj_set_width(stop, whole_px);
      fits.push_back({stop, whole_px});
    }
    const bool is_last = i + 1 == rides.size();
    const bool is_old = tone == Tone::old_data;
    if (!is_last || has_walk_out) make_inked_icon(item, kIconChevron, kChipRole, is_old ? Tone::old_data : Tone::quiet);
    // The walking figure is part of the last ride's item (UX review r6): it never stands alone on a line.
    if (is_last && has_walk_out) make_inked_icon(item, kIconWalk, kChipRole, is_old ? Tone::old_data : Tone::label);
  }
  if (!fits.empty()) {
    auto shared_fits = std::make_shared<std::vector<StopFit>>(std::move(fits));
    internal::on_event(route, LV_EVENT_SIZE_CHANGED, [route, shared_fits](lv_event_t*) { fit_stops(route, *shared_fits); });
  }
  return route;
}

bool is_wrapped(lv_obj_t* wrap) {
  const uint32_t count = lv_obj_get_child_count(wrap);
  if (count < 2) return false;
  lv_obj_t* first = lv_obj_get_child(wrap, 0);
  return lv_obj_get_y(lv_obj_get_child(wrap, static_cast<int32_t>(count) - 1)) >=
         lv_obj_get_y(first) + lv_obj_get_height(first);
}

}  // namespace ui_kit
