// make_time_ring, make_time_bar, make_spinner, add_wifi_row_icons, make_animated_wifi, make_logo.
#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ui_kit/icons.h"
#include "ui_kit/ink.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSpinnerSmallPx = 18;
constexpr int32_t kSpinnerValuePx = 44;  // a card's countdown number's digit ink (row_value: 43 px), its box 46
constexpr int32_t kSpinnerLargePx = 56;
constexpr uint32_t kSpinnerTurnMs = 1000;
constexpr int32_t kSpinnerArcDeg = 90;  // the arc that turns, on its track
constexpr int32_t kWifiIconWidth = 26;
constexpr int32_t kWifiIconHeight = 22;
constexpr int32_t kFanStroke = 3;
constexpr int32_t kLockWidth = 14;
constexpr int32_t kLockBodyHeight = 11;
constexpr int32_t kShackleRadius = 4;
constexpr uint32_t kWifiStepMs = 500;  // the animated Wi-Fi icon: one part more lit every step
constexpr int32_t kFanParts = 3;       // the dot and two arcs
constexpr int32_t kFanDotRadius = 3;
constexpr int32_t kListFanArcStep = 8;      // the Wi-Fi list's fan: arcs of radius 11 and 19 (26 wide)
constexpr int32_t kAnimatedFanArcStep = 7;  // the animated icon's: 10 and 17, so it fits a glyph's 24 px box
constexpr lv_opa_t kFanDimOpa = LV_OPA_50;  // the animated icon's unlit parts: the lit colour at half
// The logo, in parts of its size: the ring's stroke and the centre dot's radius; the ring's opening in LVGL's angles
// (0 at 3 o'clock, clockwise: 270 is 12 o'clock, 330 two o'clock).
constexpr int32_t kLogoStrokeParts = 7;
constexpr int32_t kLogoDotRadiusParts = 9;
constexpr int32_t kLogoOpenFromDeg = 270;
constexpr int32_t kLogoOpenToDeg = 330;

struct FanLook {
  lv_color_t lit;
  lv_color_t dim;
  int32_t arc_step;  // the radius added per arc
};

// iOS's Wi-Fi fan: a dot and two arcs over it, the parts past bars dimmed, centred in the object's box.
void draw_fan_parts(lv_event_t* e, int32_t bars, const FanLook& look) {
  lv_obj_t* icon_obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(icon_obj, &area);
  const int32_t outer = kFanDotRadius + (kFanParts - 1) * look.arc_step;  // the outer arc's radius
  const int32_t fan_height = outer + kFanDotRadius;
  const lv_point_t centre{(area.x1 + area.x2 + 1) / 2, area.y1 + (lv_area_get_height(&area) - fan_height) / 2 + outer};
  for (int32_t index = 0; index < kFanParts; ++index) {
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center = centre;
    arc.color = index < bars ? look.lit : look.dim;
    arc.rounded = 1;
    if (index == 0) {  // the dot
      arc.radius = kFanDotRadius;
      arc.width = kFanDotRadius;
      arc.start_angle = 0;
      arc.end_angle = 360;
    } else {
      arc.radius = static_cast<uint16_t>(kFanDotRadius + index * look.arc_step);
      arc.width = kFanStroke;
      arc.start_angle = 225;
      arc.end_angle = 315;
    }
    lv_draw_arc(lv_event_get_layer(e), &arc);
  }
}

// The Wi-Fi list's fan: bars (the event's user data) lit in the label colour.
void draw_fan(lv_event_t* e) {
  const auto bars = static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  draw_fan_parts(e, bars, {kColorLabel, kColorTertiaryLabel, kListFanArcStep});
}

// The animated Wi-Fi icon: the parts lit now are the object's user data, its tone the event's; the unlit parts the
// lit colour at half over the background (seen in light mode too).
void draw_animated_fan(lv_event_t* e) {
  lv_obj_t* icon_obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  const auto bars = static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(icon_obj)));
  const auto tone = static_cast<Tone>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  const lv_color_t lit = text_color(Role::body, tone);
  draw_fan_parts(e, bars, {lit, lv_color_mix(lit, kColorBackground, kFanDimOpa), kAnimatedFanArcStep});
}

bool are_animations_paused = false;  // set_animations_paused: the backlight is off

// The parts lit now, from the tick count, so a fan built again carries on where the old one was.
intptr_t get_lit_parts() { return static_cast<intptr_t>(1 + (lv_tick_get() / kWifiStepMs) % kFanParts); }

// Each kWifiStepMs: one part more (a redraw only when it changes), none while paused.
void step_animated_fan(lv_timer_t* timer) {
  if (are_animations_paused) return;
  auto* icon_obj = static_cast<lv_obj_t*>(lv_timer_get_user_data(timer));
  const intptr_t bars = get_lit_parts();
  if (reinterpret_cast<intptr_t>(lv_obj_get_user_data(icon_obj)) == bars) return;
  lv_obj_set_user_data(icon_obj, reinterpret_cast<void*>(bars));
  lv_obj_invalidate(icon_obj);
}

// The logo: the ring, open at the top right, and the dot at its centre, in the label colour.
void draw_logo(lv_event_t* e) {
  lv_obj_t* logo = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(logo, &area);
  const int32_t size_px = lv_area_get_width(&area);
  const lv_point_t centre{area.x1 + size_px / 2, area.y1 + size_px / 2};
  lv_draw_arc_dsc_t ring;
  lv_draw_arc_dsc_init(&ring);
  ring.center = centre;
  ring.radius = static_cast<uint16_t>(size_px / 2);
  ring.width = size_px / kLogoStrokeParts;
  ring.start_angle = kLogoOpenToDeg;
  ring.end_angle = kLogoOpenFromDeg;
  ring.rounded = 1;
  ring.color = kColorLabel;
  lv_draw_arc(lv_event_get_layer(e), &ring);
  lv_draw_arc_dsc_t dot;
  lv_draw_arc_dsc_init(&dot);
  dot.center = centre;
  dot.radius = static_cast<uint16_t>(size_px / kLogoDotRadiusParts);
  dot.width = dot.radius;
  dot.start_angle = 0;
  dot.end_angle = 360;
  dot.color = kColorLabel;
  lv_draw_arc(lv_event_get_layer(e), &dot);
}

// A padlock: a rounded body and a shackle over it, centred in the icon's height like the fan beside it.
void draw_lock(lv_event_t* e) {
  lv_obj_t* icon_obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(icon_obj, &area);
  const int32_t middle_x = area.x1 + kLockWidth / 2;
  const int32_t lift = (kWifiIconHeight - kLockBodyHeight - kShackleRadius - 1) / 2;
  const lv_area_t body{area.x1, area.y2 - lift - kLockBodyHeight + 1, area.x1 + kLockWidth - 1, area.y2 - lift};
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = kColorLabel;
  rect.bg_opa = LV_OPA_COVER;
  rect.radius = 2;
  lv_draw_rect(lv_event_get_layer(e), &rect, &body);
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.center = {middle_x, body.y1};
  arc.radius = kShackleRadius + 1;
  arc.width = 2;
  arc.start_angle = 180;
  arc.end_angle = 360;
  arc.color = kColorLabel;
  lv_draw_arc(lv_event_get_layer(e), &arc);
}

lv_obj_t* make_drawn_icon(lv_obj_t* row, int32_t width, lv_event_cb_t draw, intptr_t value,
                          int32_t height = kWifiIconHeight) {
  lv_obj_t* drawn = internal::make_box(row);
  lv_obj_set_size(drawn, width, height);
  lv_obj_add_event_cb(drawn, draw, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(value));
  tags::tag(drawn, tags::Kind::icon).icon_px = height;
  return drawn;
}

}  // namespace

lv_obj_t* make_time_ring(lv_obj_t* parent, int32_t percent, lv_color_t color, int32_t size_px) {
  lv_obj_t* arc = lv_arc_create(parent);
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(arc, size_px, size_px);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, percent);
  lv_obj_set_style_pad_all(arc, 0, 0);
  lv_obj_set_style_arc_width(arc, size(Size::ring_stroke), LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, size(Size::ring_stroke), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, kColorPressed, LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_flex_flow(arc, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(arc, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(arc, tags::Kind::widget);
  return arc;
}

namespace {

// The next code point of UTF-8 text at *at (moved past it); 0 at the end.
uint32_t next_code_point(std::string_view text, size_t* at) {
  if (*at >= text.size()) return 0;
  const auto byte = [&text](size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(text[i])); };
  const uint32_t lead = byte(*at);
  size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : 4;
  if (*at + length > text.size()) length = 1;
  uint32_t code = length == 1 ? lead : length == 2 ? lead & 0x1F : length == 3 ? lead & 0x0F : lead & 0x07;
  for (size_t i = 1; i < length; ++i) code = (code << 6) | (byte(*at + i) & 0x3F);
  *at += length;
  return code;
}

// What a one-line label draws, in screen coordinates (get_line_ink on its glyphs' own boxes): not its advance box, so
// a narrow "1" is centred on what is drawn; down, its letters' body (from the cap line, so "Gå" is not centred on its
// å's ring). Empty when nothing draws.
std::optional<InkBox> get_label_ink(lv_obj_t* label) {
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const int32_t letter_space = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
  const std::string_view text = lv_label_get_text(label);
  std::vector<GlyphInk> glyphs;
  for (size_t at = 0; at < text.size();) {
    const uint32_t letter = next_code_point(text, &at);
    size_t after = at;
    const uint32_t next = next_code_point(text, &after);
    GlyphInk ink{.advance = static_cast<int32_t>(lv_font_get_glyph_width(font, letter, next)),
                 .is_on_cap_line = (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9')};
    lv_font_glyph_dsc_t glyph{};
    if (lv_font_get_glyph_dsc(font, &glyph, letter, next)) {
      ink.ofs_x = glyph.ofs_x;
      ink.box_w = glyph.box_w;
      ink.ofs_y = glyph.ofs_y;
      ink.box_h = glyph.box_h;
    }
    glyphs.push_back(ink);
  }
  const std::optional<InkBox> line = get_line_ink(glyphs, lv_font_get_line_height(font), font->base_line, letter_space);
  if (!line) return std::nullopt;
  lv_area_t content;
  lv_obj_get_content_coords(label, &content);
  const std::string whole(text);
  int32_t x = content.x1;
  if (lv_obj_get_style_text_align(label, LV_PART_MAIN) == LV_TEXT_ALIGN_CENTER) {
    x += (lv_area_get_width(&content) - lv_text_get_width(whole.c_str(), static_cast<uint32_t>(whole.size()), font,
                                                         letter_space)) /
         2;
  }
  return InkBox{x + line->x1, content.y1 + line->y1, x + line->x2, content.y1 + line->y2};
}

// How far a ring line leans right of its ink's middle: a ring word with a capital ("Gå", not "出門") leans left by
// Size::ring_word_lean (owner-tuned); any other line 0.
int32_t get_lean(lv_obj_t* label) {
  const tags::Tag* tag = tags::get_tag(label);
  if (tag == nullptr || tag->kind != tags::Kind::text || tag->role != Role::ring_word) return 0;
  const std::string_view text = lv_label_get_text(label);
  const bool has_capital = std::any_of(text.begin(), text.end(), [](char letter) { return letter >= 'A' && letter <= 'Z'; });
  return has_capital ? -size(Size::ring_word_lean) : 0;
}

}  // namespace

void centre_ring_block(lv_obj_t* ring, lv_obj_t* column, std::span<lv_obj_t* const> labels) {
  lv_obj_set_style_translate_y(column, 0, 0);
  for (lv_obj_t* label : labels) lv_obj_set_style_translate_x(label, 0, 0);
  lv_obj_update_layout(lv_obj_get_screen(ring));
  lv_area_t area;
  lv_obj_get_coords(ring, &area);
  std::vector<InkBox> lines;
  for (lv_obj_t* label : labels) {
    const std::optional<InkBox> ink = get_label_ink(label);
    if (!ink) continue;
    const int32_t shift = get_centring_shift(area.x1, area.x2, ink->x1, ink->x2) + get_lean(label);
    lv_obj_set_style_translate_x(label, shift, 0);
    lines.push_back({ink->x1 + shift, ink->y1, ink->x2 + shift, ink->y2});
  }
  const double allowed = lv_obj_get_width(ring) / 2.0 - size(Size::ring_stroke) - gap(Gap::columns);
  lv_obj_set_style_translate_y(column, get_ring_block_shift({area.x1, area.y1, area.x2, area.y2}, lines, allowed), 0);
  lv_obj_update_layout(lv_obj_get_screen(ring));
}

lv_obj_t* make_route_wrap(lv_obj_t* parent) {
  lv_obj_t* route = wrap(parent, Gap::in_line);  // Gap::in_line between the lines
  lv_obj_set_width(route, LV_PCT(100));
  lv_obj_set_style_pad_column(route, size(Size::route_chevron_gap), 0);
  tags::tag(route, tags::Kind::container).gap.reset();
  return route;
}

lv_obj_t* make_time_bar(lv_obj_t* parent, int32_t percent, lv_color_t color) {
  lv_obj_t* bar = lv_bar_create(parent);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_height(bar, size(Size::time_bar));
  lv_obj_set_style_min_width(bar, size(Size::touch), 0);
  lv_bar_set_range(bar, 0, 100);
  lv_bar_set_value(bar, percent, LV_ANIM_OFF);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(bar, kColorFill, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, color, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_pad_all(bar, 0, 0);
  tags::tag(bar, tags::Kind::icon).icon_px = size(Size::time_bar);
  return bar;
}

void update_time_ring(lv_obj_t* ring, int32_t percent, lv_color_t color) {
  if (lv_arc_get_value(ring) != percent) lv_arc_set_value(ring, percent);
  if (!lv_color_eq(lv_obj_get_style_arc_color(ring, LV_PART_INDICATOR), color)) {
    lv_obj_set_style_arc_color(ring, color, LV_PART_INDICATOR);
  }
}

void update_time_bar(lv_obj_t* bar, int32_t percent, lv_color_t color) {
  if (lv_bar_get_value(bar) != percent) lv_bar_set_value(bar, percent, LV_ANIM_OFF);
  if (!lv_color_eq(lv_obj_get_style_bg_color(bar, LV_PART_INDICATOR), color)) {
    lv_obj_set_style_bg_color(bar, color, LV_PART_INDICATOR);
  }
}

// The spinner's turn: a fixed arc on its track, rotated at one steady rate. LVGL's own
// lv_spinner grows and shrinks its arc and eases its start, so it looked as if it jumped back and started again; and
// its animation began at the same angle on every build, so a screen built again (a load state, a Wi-Fi scan) restarted
// it. The angle comes from the tick count instead: every spinner, new or old, stands where the clock puts it, so a
// rebuilt one carries on where the old one was.
void turn_spinner(void* spinner, int32_t) {
  auto* arc = static_cast<lv_obj_t*>(spinner);
  const auto angle = static_cast<int32_t>((lv_tick_get() % kSpinnerTurnMs) * 360 / kSpinnerTurnMs);
  if (lv_arc_get_rotation(arc) != angle) lv_arc_set_rotation(arc, angle);
}

lv_obj_t* make_spinner(lv_obj_t* parent, SpinnerSize spinner_size) {
  const int32_t size_px = spinner_size == SpinnerSize::small   ? kSpinnerSmallPx
                          : spinner_size == SpinnerSize::value ? kSpinnerValuePx
                                                               : kSpinnerLargePx;
  lv_obj_t* spinner = lv_arc_create(parent);
  lv_obj_remove_style_all(spinner);
  lv_obj_remove_flag(spinner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(spinner, size_px, size_px);
  lv_arc_set_bg_angles(spinner, 0, 360);
  lv_arc_set_angles(spinner, 0, kSpinnerArcDeg);
  turn_spinner(spinner, 0);
  lv_anim_t turn;
  lv_anim_init(&turn);
  lv_anim_set_var(&turn, spinner);
  lv_anim_set_exec_cb(&turn, turn_spinner);
  lv_anim_set_values(&turn, 0, 360);  // unused: turn_spinner reads the tick
  lv_anim_set_duration(&turn, kSpinnerTurnMs);
  lv_anim_set_repeat_count(&turn, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&turn);  // LVGL deletes it with the spinner
  const int32_t stroke = spinner_size == SpinnerSize::small ? 3 : spinner_size == SpinnerSize::value ? 4 : 5;
  lv_obj_set_style_arc_width(spinner, stroke, 0);
  lv_obj_set_style_arc_color(spinner, kColorFill, 0);
  lv_obj_set_style_arc_rounded(spinner, true, 0);
  lv_obj_set_style_arc_width(spinner, stroke, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, kColorSecondaryLabel, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(spinner, true, LV_PART_INDICATOR);
  tags::tag(spinner, tags::Kind::icon).icon_px = size_px;
  return spinner;
}

void add_wifi_row_icons(lv_obj_t* row, bool is_locked, int32_t bars) {
  if (is_locked) make_drawn_icon(row, kLockWidth, draw_lock, 0);
  make_drawn_icon(row, kWifiIconWidth, draw_fan, bars);
}

lv_obj_t* make_animated_wifi(lv_obj_t* parent, Tone tone) {
  const int32_t box = size(Size::icon);  // a glyph icon's box, so the words after it line up with every notice's
  lv_obj_t* fan = make_drawn_icon(parent, box, draw_animated_fan, static_cast<intptr_t>(tone), box);
  lv_obj_set_user_data(fan, reinterpret_cast<void*>(get_lit_parts()));
  // A timer a quarter step long, so the parts follow the tick's steps closely; deleted with the icon.
  lv_timer_t* timer = lv_timer_create(step_animated_fan, kWifiStepMs / 4, fan);
  lv_obj_add_event_cb(
      fan, [](lv_event_t* e) { lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e))); },
      LV_EVENT_DELETE, timer);
  return fan;
}

void set_animations_paused(bool is_paused) { are_animations_paused = is_paused; }

lv_obj_t* make_joining_wifi_line(lv_obj_t* parent, std::string_view words) {
  lv_obj_t* row = line(parent, Gap::icon_text);
  make_animated_wifi(row, Tone::quiet);
  text(row, Role::quiet, words);
  return row;
}

lv_obj_t* make_logo(lv_obj_t* parent, int32_t size_px) {
  lv_obj_t* logo = internal::make_box(parent);
  lv_obj_set_size(logo, size_px, size_px);
  lv_obj_add_event_cb(logo, draw_logo, LV_EVENT_DRAW_MAIN, nullptr);
  tags::tag(logo, tags::Kind::icon).icon_px = size_px;
  return logo;
}

}  // namespace ui_kit
