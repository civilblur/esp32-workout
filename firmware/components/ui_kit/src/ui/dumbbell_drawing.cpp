// make_dumbbell_drawing (Dumbbell.dc.html's side view), and the dumbbell and how-to layers' arrow and outline box.
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// The mockup's units (a 440 x 124 box), drawn at 92 %.
constexpr int32_t kScalePct = 92;
constexpr int32_t kBoxUnits = 440;
constexpr int32_t kAxisY = 52;
constexpr int32_t kGripX = 170, kGripW = 100, kGripH = 10;
constexpr int32_t kInnerCollarW = 8, kInnerCollarH = 28;
constexpr int32_t kEndCollarW = 6, kEndCollarH = 22;
constexpr int32_t kSleeveH = 8, kSleeveTail = 8;  // past the end collar
constexpr int32_t kPlateGap = 4;
constexpr int32_t kPlatesFromX = kGripX - kInnerCollarW - 2;
constexpr int32_t kPlateRoom = kPlatesFromX - kSleeveTail - kEndCollarW;
constexpr int32_t kMaxPlateH = 104;  // the axis to the labels
constexpr int32_t kMinPlateW = 3;
constexpr int32_t kLabelY = 99;    // px: under the highest plate
constexpr int32_t kLabelGap = 4;   // px, between two weights
constexpr int32_t kHeight = kLabelY + 17;
constexpr int32_t kDashPx = 3, kDashGapPx = 2;

constexpr int32_t kArrowW = 24, kArrowH = 48;

constexpr int32_t to_px(int32_t units) { return (units * kScalePct + 50) / 100; }
constexpr int32_t to_units(int32_t px) { return (px * 100 + kScalePct - 1) / kScalePct; }
constexpr int32_t kWidth = to_px(kBoxUnits);

enum class PartLook { solid, plate, missing };
struct Part {
  lv_area_t area;  // from the drawing's corner, px
  PartLook look;
};

// A part of the left side, centred on the axis; x and w in units.
Part make_part(int32_t x, int32_t w, int32_t h, PartLook look) {
  return {{to_px(x), to_px(kAxisY - h / 2), to_px(x + w) - 1, to_px(kAxisY - h / 2 + h) - 1}, look};
}

Part mirror(const Part& part) {
  Part other = part;
  other.area.x1 = kWidth - 1 - part.area.x2;
  other.area.x2 = kWidth - 1 - part.area.x1;
  return other;
}

int32_t get_plate_width(int32_t weight_g) { return weight_g >= 2500 ? 26 : weight_g >= 1250 ? 22 : 18; }
int32_t get_plate_height(int32_t weight_g) {
  return std::min<int32_t>(32 + (std::min<int32_t>(weight_g, 100'000) * 28 + 500) / 1000, kMaxPlateH);
}

int32_t get_label_width(const std::string& words) {
  return lv_text_get_width(words.c_str(), static_cast<uint32_t>(words.size()), &font_label, 0);
}

// A weight centred under centre_px, without the label role's tracking: the plates stand close.
void add_label(lv_obj_t* drawing, const std::string& words, int32_t centre_px, Tone tone) {
  lv_obj_t* label = text(drawing, Role::label, words, tone);
  lv_obj_set_style_text_letter_space(label, 0, 0);
  lv_obj_set_pos(label, centre_px - get_label_width(words) / 2, kLabelY);
}

struct PlatePlace {
  int32_t x, w;
};

// The left side's plates from the grip outwards. When all their weights fit under them, apart enough for that; else
// the mockup's spacing, narrowed until the side fits the sleeve.
std::vector<PlatePlace> place_plates(const std::vector<DumbbellPlate>& side, bool& has_every_label) {
  std::vector<PlatePlace> places;
  int32_t edge = kPlatesFromX;
  int32_t centre = 0, label_w = 0;
  for (const DumbbellPlate& plate : side) {
    const int32_t w = get_plate_width(plate.weight_g);
    int32_t x = edge - w;
    const int32_t next_w = get_label_width(plate.label);
    if (!places.empty()) x = std::min<int32_t>(x, centre - to_units((label_w + next_w + 1) / 2 + kLabelGap) - w / 2);
    places.push_back({x, w});
    centre = x + w / 2;
    label_w = next_w;
    edge = x - kPlateGap;
  }
  has_every_label = places.empty() || places.back().x >= kPlatesFromX - kPlateRoom;
  if (has_every_label) return places;

  int32_t length = 0;
  for (const DumbbellPlate& plate : side) length += get_plate_width(plate.weight_g) + kPlateGap;
  places.clear();
  int32_t done = 0;
  for (const DumbbellPlate& plate : side) {
    const int32_t next = done + get_plate_width(plate.weight_g) + kPlateGap;
    const int32_t from = kPlatesFromX - done * std::min<int32_t>(length, kPlateRoom) / length;
    const int32_t to = kPlatesFromX - next * std::min<int32_t>(length, kPlateRoom) / length;
    const int32_t w = std::max<int32_t>(from - to - 1, kMinPlateW);
    places.push_back({from - w, w});
    done = next;
  }
  return places;
}

void draw_part(lv_layer_t* layer, const Part& part, lv_point_t origin) {
  lv_area_t area = part.area;
  lv_area_move(&area, origin.x, origin.y);
  lv_draw_rect_dsc_t box;
  lv_draw_rect_dsc_init(&box);
  box.bg_color = part.look == PartLook::plate ? kColorAccentFill : kColorBackground;
  box.border_color = part.look == PartLook::plate ? kColorAccent : kColorSecondaryLabel;
  box.border_width = part.look == PartLook::missing ? 0 : kSeparatorPx;
  lv_draw_rect(layer, &box, &area);
  if (part.look != PartLook::missing) return;
  lv_draw_line_dsc_t dash;
  lv_draw_line_dsc_init(&dash);
  dash.color = kColorWarn;
  dash.width = kSeparatorPx;
  dash.dash_width = kDashPx;
  dash.dash_gap = kDashGapPx;
  const auto draw = [layer, &dash](int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    dash.p1 = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y1)};
    dash.p2 = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y2)};
    lv_draw_line(layer, &dash);
  };
  draw(area.x1, area.y1, area.x2 + 1, area.y1);
  draw(area.x1, area.y2, area.x2 + 1, area.y2);
  draw(area.x1, area.y1, area.x1, area.y2 + 1);
  draw(area.x2, area.y1, area.x2, area.y2 + 1);
}

}  // namespace

lv_obj_t* make_outline_box(lv_obj_t* parent, Tone tone, bool is_padded) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_border_width(box, kSeparatorPx, 0);
  lv_obj_set_style_border_color(box, tone == Tone::warn ? kColorWarn : kColorSeparator, 0);
  if (is_padded) {
    lv_obj_set_style_pad_ver(box, kSpace8, 0);
    lv_obj_set_style_pad_hor(box, kSpace12, 0);
  }
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  tags::tag(box, tags::Kind::widget);
  return box;
}

lv_obj_t* make_flow_arrow(lv_obj_t* parent) {
  lv_obj_t* arrow = internal::make_box(parent);
  lv_obj_set_size(arrow, kArrowW, kArrowH);
  tags::tag(arrow, tags::Kind::widget);
  internal::on_event(arrow, LV_EVENT_DRAW_MAIN_END, [](lv_event_t* e) {
    lv_area_t area;
    lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_current_target(e)), &area);
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = kColorSecondaryLabel;
    dsc.width = 1;
    const auto draw = [&](int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
      dsc.p1 = {static_cast<lv_value_precise_t>(area.x1 + x1), static_cast<lv_value_precise_t>(area.y1 + y1)};
      dsc.p2 = {static_cast<lv_value_precise_t>(area.x1 + x2), static_cast<lv_value_precise_t>(area.y1 + y2)};
      lv_draw_line(lv_event_get_layer(e), &dsc);
    };
    draw(2, 24, 21, 24);
    draw(16, 19, 21, 24);
    draw(21, 24, 16, 29);
  });
  return arrow;
}

lv_obj_t* make_dumbbell_drawing(lv_obj_t* parent, const DumbbellSpec& spec) {
  lv_obj_t* drawing = internal::make_box(parent);
  lv_obj_set_size(drawing, kWidth, kHeight);
  tags::tag(drawing, tags::Kind::widget);

  bool has_every_label = true;
  const std::vector<PlatePlace> places = place_plates(spec.side, has_every_label);
  const int32_t collar_x = kGripX - kInnerCollarW;
  const int32_t end_x = (places.empty() ? kPlatesFromX : places.back().x - kPlateGap) - kEndCollarW;
  const int32_t sleeve_x = end_x - kSleeveTail;

  auto parts = std::make_shared<std::vector<Part>>();
  const auto add_both = [&parts](const Part& part) {
    parts->push_back(part);
    parts->push_back(mirror(part));
  };
  // Sleeves first: the plates, filled, sit on top of them.
  add_both(make_part(sleeve_x, collar_x - sleeve_x, kSleeveH, PartLook::solid));
  parts->push_back(make_part(kGripX, kGripW, kGripH, PartLook::solid));
  add_both(make_part(end_x, kEndCollarW, kEndCollarH, PartLook::solid));
  add_both(make_part(collar_x, kInnerCollarW, kInnerCollarH, PartLook::solid));

  int32_t named_left = kWidth;  // the left edge of the weight last named on this side
  for (size_t index = 0; index < places.size(); ++index) {
    const DumbbellPlate& plate = spec.side[index];
    const Part part = make_part(places[index].x, places[index].w, get_plate_height(plate.weight_g),
                                plate.is_missing ? PartLook::missing : PartLook::plate);
    add_both(part);
    const int32_t centre = (part.area.x1 + part.area.x2 + 1) / 2;
    const int32_t width = get_label_width(plate.label);
    const bool is_new_weight = index == 0 || spec.side[index - 1].weight_g != plate.weight_g;
    const bool fits = centre + width / 2 + kLabelGap <= named_left && centre - width / 2 >= 0;
    if (!has_every_label && !(is_new_weight && fits)) continue;
    const Tone tone = plate.is_missing ? Tone::warn : Tone::label;
    add_label(drawing, plate.label, centre, tone);
    add_label(drawing, plate.label, kWidth - centre, tone);
    named_left = centre - width / 2;
  }
  add_label(drawing, spec.handle_label, kWidth / 2, Tone::normal);

  internal::on_event(drawing, LV_EVENT_DRAW_MAIN_END, [parts](lv_event_t* e) {
    lv_area_t area;
    lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_current_target(e)), &area);
    for (const Part& part : *parts) draw_part(lv_event_get_layer(e), part, {area.x1, area.y1});
  });
  return drawing;
}

}  // namespace ui_kit
