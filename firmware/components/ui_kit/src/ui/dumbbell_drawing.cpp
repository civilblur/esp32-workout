// make_dumbbell_drawing (Dumbbell.dc.html's side view) and its plate motion (ui_kit/dumbbell_motion.h), and the dumbbell
// and how-to layers' arrow and outline box.
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui_kit/dumbbell_motion.h"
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
// The handle bracket (DESIGN-LANGUAGE "Motion", the web's twin): under the grip from inner collar to inner collar,
// its ticks pointing up at it, its words under it. Between the sides' plates, which never come inside the collars,
// and above the plates' weights; px.
constexpr int32_t kHandleBracketY = 68;  // its line; the inner collars end at 60
constexpr int32_t kBracketTickPx = 4;
constexpr int32_t kHandleLabelY = 72;  // its words, 16 high: clear of the weights at kLabelY

constexpr int32_t kArrowW = 24, kArrowH = 48;

constexpr int32_t to_px(int32_t units) { return (units * kScalePct + 50) / 100; }
constexpr int32_t to_units(int32_t px) { return (px * 100 + kScalePct - 1) / kScalePct; }
constexpr int32_t kWidth = to_px(kBoxUnits);

enum class PartLook { solid, plate, missing };
struct Part {
  lv_area_t area;  // from the drawing's corner, px
  PartLook look;
  lv_opa_t opa = LV_OPA_COVER;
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

// The handle bracket's words, centred under the grip, without the label role's tracking (as the weights): with it,
// HANDLE 12.75 KG would be wider than the room between the plates. Handles stop at 10 kg in 0.25 kg steps
// (equipment_draft.cpp, the web's HANDLE_MAX_G), so the widest, HANDLE 9.75 KG (about 95 px of the about 111 free),
// stays clear of them; decode_handle and plan_dumbbell take up to 100 kg, so a higher cap needs this checked again.
lv_obj_t* add_handle_label(lv_obj_t* drawing, const std::string& words) {
  lv_obj_t* label = text(drawing, Role::label, words);
  lv_obj_set_style_text_letter_space(label, 0, 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, kHandleLabelY);
  return label;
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

int32_t get_centre_px(int32_t x, int32_t w) { return (to_px(x) + to_px(x + w)) / 2; }

// Where a load puts each plate of a side, which have their weight under them, and the end collar.
struct Targets {
  std::vector<PlateTarget> plates;
  int32_t end_x = 0;
};
Targets make_targets(const DumbbellSpec& spec) {
  bool has_every_label = true;
  const std::vector<PlatePlace> places = place_plates(spec.side, has_every_label);
  Targets targets;
  targets.end_x = (places.empty() ? kPlatesFromX : places.back().x - kPlateGap) - kEndCollarW;
  int32_t named_left = kWidth;  // the left edge of the weight last named on this side
  for (size_t index = 0; index < places.size(); ++index) {
    const DumbbellPlate& plate = spec.side[index];
    const int32_t centre = get_centre_px(places[index].x, places[index].w);
    const int32_t width = get_label_width(plate.label);
    const bool is_new_weight = index == 0 || spec.side[index - 1].weight_g != plate.weight_g;
    const bool fits = centre + width / 2 + kLabelGap <= named_left && centre - width / 2 >= 0;
    const bool is_named = has_every_label || (is_new_weight && fits);
    if (is_named) named_left = centre - width / 2;
    targets.plates.push_back({.weight_g = plate.weight_g, .is_missing = plate.is_missing, .x = places[index].x,
                              .w = places[index].w, .is_named = is_named});
  }
  return targets;
}

void draw_part(lv_layer_t* layer, const Part& part, lv_point_t origin) {
  lv_area_t area = part.area;
  lv_area_move(&area, origin.x, origin.y);
  lv_draw_rect_dsc_t box;
  lv_draw_rect_dsc_init(&box);
  box.bg_color = part.look == PartLook::plate ? kColorAccentFill : kColorBackground;
  box.bg_opa = part.opa;
  box.border_color = part.look == PartLook::plate ? kColorAccent : kColorSecondaryLabel;
  box.border_width = part.look == PartLook::missing ? 0 : kSeparatorPx;
  box.border_opa = part.opa;
  lv_draw_rect(layer, &box, &area);
  if (part.look != PartLook::missing) return;
  lv_draw_line_dsc_t dash;
  lv_draw_line_dsc_init(&dash);
  dash.color = kColorWarn;
  dash.opa = part.opa;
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

// The handle bracket's line: from the grip's left end to its right, a tick up at each end.
void draw_handle_bracket(lv_layer_t* layer, lv_point_t origin) {
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = kColorSecondaryLabel;  // as its words: the separator colour is too faint to tie them to the grip
  line.width = kSeparatorPx;
  const int32_t left = origin.x + to_px(kGripX), right = origin.x + to_px(kGripX + kGripW) - 1;
  const int32_t y = origin.y + kHandleBracketY, top = y - kBracketTickPx;
  const auto draw = [layer, &line](int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    line.p1 = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y1)};
    line.p2 = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y2)};
    lv_draw_line(layer, &line);
  };
  // An end is one past the last pixel, as draw_part's dashes.
  draw(left, top, left, y + 1);
  draw(left, y, right + 1, y);
  draw(right, top, right, y + 1);
}

// A plate's weight under it, centred on centre_px, without the label role's tracking (the plates stand close).
void draw_weight(lv_layer_t* layer, const std::string& words, int32_t centre_px, Tone tone, int32_t opa,
                 lv_point_t origin) {
  lv_draw_label_dsc_t label;
  lv_draw_label_dsc_init(&label);
  label.text = words.c_str();
  label.text_local = 1;
  label.font = internal::get_role_font(Role::label);
  label.letter_space = 0;
  label.color = text_color(Role::label, tone);
  label.opa = static_cast<lv_opa_t>(opa);
  label.align = LV_TEXT_ALIGN_CENTER;
  // Centred in a box a little wider than the words, so rounding never wraps them.
  const int32_t half = get_label_width(words) / 2 + kLabelGap;
  const lv_area_t area{origin.x + centre_px - half, origin.y + kLabelY, origin.x + centre_px + half - 1,
                       origin.y + kHeight - 1};
  lv_draw_label(layer, &label, &area);
}

// One drawing's state: the motion, and every weight's words it has shown (a plate coming off keeps its words).
struct Drawing {
  DumbbellMotion motion{kPlateGap + kEndCollarW, kSleeveTail};  // the sleeve's tail stays inside the drawing
  DumbbellFrame frame;  // each redraw's, kept: no allocation per frame
  DumbbellSpec spec;
  std::vector<PlateTarget> plates;  // where the last load puts them
  int32_t end_x = 0;
  std::map<int32_t, std::string> words;
  lv_obj_t* handle_label = nullptr;  // the handle bracket's words
};

void draw(lv_obj_t* obj, Drawing& drawing, lv_layer_t* layer) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_point_t origin{area.x1, area.y1};
  drawing.motion.get_frame(lv_tick_get(), drawing.frame);
  const DumbbellFrame& frame = drawing.frame;
  const int32_t collar_x = kGripX - kInnerCollarW;
  const int32_t sleeve_x = std::max<int32_t>(frame.end_x - kSleeveTail, 0);
  const auto draw_both = [&](const Part& part) {
    draw_part(layer, part, origin);
    draw_part(layer, mirror(part), origin);
  };
  // The sleeves and the grip, the plates over them, then the collars (the end collar never stands over a plate).
  draw_both(make_part(sleeve_x, collar_x - sleeve_x, kSleeveH, PartLook::solid));
  draw_part(layer, make_part(kGripX, kGripW, kGripH, PartLook::solid), origin);
  for (const PlateFrame& plate : frame.plates) {
    Part part = make_part(plate.x, plate.w, get_plate_height(plate.weight_g),
                          plate.is_missing ? PartLook::missing : PartLook::plate);
    part.opa = static_cast<lv_opa_t>(plate.opa);
    draw_both(part);
  }
  draw_both(make_part(frame.end_x, kEndCollarW, kEndCollarH, PartLook::solid));
  draw_both(make_part(collar_x, kInnerCollarW, kInnerCollarH, PartLook::solid));
  draw_handle_bracket(layer, origin);
  for (const PlateFrame& plate : frame.plates) {
    if (plate.label_opa <= 0) continue;
    const auto words = drawing.words.find(plate.weight_g);
    if (words == drawing.words.end()) continue;
    const int32_t centre = get_centre_px(plate.x, plate.w);
    const Tone tone = plate.is_missing ? Tone::warn : Tone::label;
    draw_weight(layer, words->second, centre, tone, plate.label_opa, origin);
    draw_weight(layer, words->second, kWidth - centre, tone, plate.label_opa, origin);
  }
}

void redraw_frame(void* obj, int32_t /*elapsed_ms*/) { lv_obj_invalidate(static_cast<lv_obj_t*>(obj)); }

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
  lv_obj_t* obj = internal::make_box(parent);
  lv_obj_set_size(obj, kWidth, kHeight);
  tags::tag(obj, tags::Kind::widget);
  auto drawing = std::make_shared<Drawing>();
  drawing->spec = spec;
  for (const DumbbellPlate& plate : spec.side) drawing->words[plate.weight_g] = plate.label;
  const Targets targets = make_targets(spec);
  drawing->motion.show(targets.plates, targets.end_x);
  drawing->frame.plates.reserve(targets.plates.size() * 2 + 8);
  drawing->plates = targets.plates;
  drawing->end_x = targets.end_x;
  drawing->handle_label = add_handle_label(obj, spec.handle_label);
  lv_obj_set_user_data(obj, drawing.get());  // update_dumbbell_drawing's; the handler keeps it
  internal::on_event(obj, LV_EVENT_DRAW_MAIN_END,
                     [obj, drawing](lv_event_t* e) { draw(obj, *drawing, lv_event_get_layer(e)); });
  return obj;
}

void update_dumbbell_drawing(lv_obj_t* obj, const DumbbellSpec& spec) {
  auto* drawing = static_cast<Drawing*>(lv_obj_get_user_data(obj));
  if (drawing == nullptr) return;
  if (spec.handle_label != drawing->spec.handle_label) set_text(drawing->handle_label, spec.handle_label);
  drawing->spec = spec;
  for (const DumbbellPlate& plate : spec.side) drawing->words[plate.weight_g] = plate.label;
  const Targets targets = make_targets(spec);
  if (targets.plates == drawing->plates && targets.end_x == drawing->end_x) return;  // the same load: a run plays on
  drawing->plates = targets.plates;
  drawing->end_x = targets.end_x;
  drawing->frame.plates.reserve(targets.plates.size() * 2 + 8);  // here, not in a redraw
  drawing->motion.move_to(targets.plates, targets.end_x, lv_tick_get());
  lv_obj_invalidate(obj);
  // A frame each LVGL period until the run ends, then one more for its last frame. A run in progress is replaced, so
  // runs never queue. LVGL deletes the animation with the drawing.
  lv_anim_delete(obj, redraw_frame);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, obj);
  lv_anim_set_exec_cb(&anim, redraw_frame);
  lv_anim_set_values(&anim, 0, static_cast<int32_t>(kPlateRunMs));
  lv_anim_set_duration(&anim, kPlateRunMs);
  lv_anim_set_user_data(&anim, obj);
  lv_anim_set_completed_cb(&anim,
                           [](lv_anim_t* done) { lv_obj_invalidate(static_cast<lv_obj_t*>(lv_anim_get_user_data(done))); });
  lv_anim_start(&anim);
}

bool is_dumbbell_drawing_moving(lv_obj_t* obj) {
  const auto* drawing = static_cast<const Drawing*>(lv_obj_get_user_data(obj));
  return drawing != nullptr && drawing->motion.is_moving(lv_tick_get());
}

int32_t count_dumbbell_named_plates(lv_obj_t* obj) {
  const auto* drawing = static_cast<const Drawing*>(lv_obj_get_user_data(obj));
  if (drawing == nullptr) return 0;
  const Targets targets = make_targets(drawing->spec);
  return static_cast<int32_t>(std::ranges::count_if(targets.plates, [](const PlateTarget& p) { return p.is_named; }));
}

}  // namespace ui_kit
