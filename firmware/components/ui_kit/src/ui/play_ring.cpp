// make_play_ring, make_skip_button, make_level_bars: see ui_kit/widgets.h.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// Music.dc.html and SessionSet.dc.html's bar.
constexpr int32_t kLargeRingPx = 104;
constexpr int32_t kSmallRingPx = 40;
constexpr int32_t kTickCount = 60;
constexpr int32_t kTickInnerPx = 45;
constexpr int32_t kTickOuterPx = 51;
constexpr int32_t kTickWidthPx = 2;
constexpr int32_t kLargeDiscPx = 38;  // radius
constexpr int32_t kSmallDiscPx = 14;
constexpr int32_t kSmallRingRadiusPx = 19;  // the arc's outer edge
constexpr int32_t kSmallRingWidthPx = 2;
constexpr int32_t kTopDegrees = 270;  // LVGL's 0 is at 3 o'clock

constexpr int32_t kLargeSkipPx = 64;
constexpr int32_t kSmallSkipWidthPx = 40;

constexpr std::array<int32_t, 4> kPlayingBarPx{6, 12, 9, 14};
constexpr int32_t kPausedBarPx = 3;
constexpr int32_t kBarWidthPx = 3;
constexpr int32_t kBarGapPx = kSpace2;
constexpr int32_t kBarsHeightPx = 14;

struct Ring {
  lv_obj_t* glyph = nullptr;
  bool is_large = false;
  int32_t permille = 0;
  bool is_playing = false;
  bool is_enabled = false;
};

void draw_disc(lv_layer_t* layer, const Ring& ring, int32_t cx, int32_t cy, bool is_pressed) {
  const int32_t radius = ring.is_large ? kLargeDiscPx : kSmallDiscPx;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.radius = LV_RADIUS_CIRCLE;
  dsc.bg_color = is_pressed ? kColorAccent : kColorAccentFill;
  dsc.bg_opa = ring.is_enabled ? LV_OPA_COVER : LV_OPA_TRANSP;
  dsc.border_color = ring.is_enabled ? kColorAccent : kColorOff;
  dsc.border_width = kSeparatorPx;
  const lv_area_t area{cx - radius, cy - radius, cx + radius - 1, cy + radius - 1};
  lv_draw_rect(layer, &dsc, &area);
}

// The position as ticks, the first at 12 o'clock.
void draw_ticks(lv_layer_t* layer, const Ring& ring, int32_t cx, int32_t cy) {
  const int32_t lit = ring.is_enabled ? (ring.permille * kTickCount + 500) / 1000 : 0;
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.width = kTickWidthPx;
  for (int32_t tick = 0; tick < kTickCount; ++tick) {
    // The middle of the tick; 0 is 12 o'clock.
    const float angle = (static_cast<float>(tick) + 0.17F) * 2.0F * std::numbers::pi_v<float> / kTickCount;
    const float x = std::sin(angle);
    const float y = -std::cos(angle);
    const auto to_point = [&](int32_t radius) {
      return lv_point_precise_t{
          static_cast<lv_value_precise_t>(std::lround(static_cast<float>(cx) - 0.5F + x * static_cast<float>(radius))),
          static_cast<lv_value_precise_t>(std::lround(static_cast<float>(cy) - 0.5F + y * static_cast<float>(radius)))};
    };
    dsc.color = tick < lit ? kColorAccent : kColorOff;
    dsc.p1 = to_point(kTickInnerPx);
    dsc.p2 = to_point(kTickOuterPx);
    lv_draw_line(layer, &dsc);
  }
}

// The position as an arc over a track.
void draw_arc_ring(lv_layer_t* layer, const Ring& ring, int32_t cx, int32_t cy) {
  lv_draw_arc_dsc_t dsc;
  lv_draw_arc_dsc_init(&dsc);
  dsc.center = {cx, cy};
  dsc.radius = kSmallRingRadiusPx;
  dsc.width = kSmallRingWidthPx;
  dsc.color = kColorOff;
  dsc.start_angle = 0;
  dsc.end_angle = 360;
  lv_draw_arc(layer, &dsc);
  const int32_t degrees = ring.is_enabled ? ring.permille * 360 / 1000 : 0;
  if (degrees <= 0) return;
  dsc.color = kColorAccent;
  if (degrees < 360) {
    dsc.start_angle = kTopDegrees;
    dsc.end_angle = (kTopDegrees + degrees) % 360;
  }
  lv_draw_arc(layer, &dsc);
}

void draw_ring(lv_event_t* e, const Ring& ring) {
  auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const int32_t cx = area.x1 + lv_area_get_width(&area) / 2;
  const int32_t cy = area.y1 + lv_area_get_height(&area) / 2;
  lv_layer_t* layer = lv_event_get_layer(e);
  if (ring.is_large) {
    draw_ticks(layer, ring, cx, cy);
  } else {
    draw_arc_ring(layer, ring, cx, cy);
  }
  draw_disc(layer, ring, cx, cy, lv_obj_has_state(obj, LV_STATE_PRESSED));
}

// The large ring's triangle has a font of its own (the mockup's size); the box holds either, its glyph centred.
void set_large_glyph_font(lv_obj_t* glyph, bool is_playing) {
  const lv_font_t& font = is_playing ? font_icon : font_icon_ring;
  lv_obj_set_style_text_font(glyph, &font, 0);
  lv_obj_set_style_pad_top(glyph, (font_icon_ring.line_height - font.line_height) / 2, 0);
}

void apply_glyph(const Ring& ring, bool is_pressed) {
  if (ring.is_large) set_large_glyph_font(ring.glyph, ring.is_playing);
  lv_label_set_text_static(ring.glyph, ring.is_playing ? kIconPause : kIconPlayArrow);
  const lv_color_t color = !ring.is_enabled ? kColorOff : (is_pressed ? kColorBackground : kColorAccentText);
  lv_obj_set_style_text_color(ring.glyph, color, 0);
}

void set_clickable(lv_obj_t* obj, bool is_clickable) {
  if (is_clickable) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_state(obj, LV_STATE_PRESSED);
  }
}

void center_content(lv_obj_t* obj) {
  lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
}

}  // namespace

lv_obj_t* make_play_ring(lv_obj_t* parent, bool is_large) {
  auto ring = std::make_shared<Ring>();
  ring->is_large = is_large;
  lv_obj_t* obj = internal::make_box(parent);
  const int32_t px = is_large ? kLargeRingPx : kSmallRingPx;
  lv_obj_set_size(obj, px, px);
  if (px < kMinTouchPx) lv_obj_set_ext_click_area(obj, (kMinTouchPx - px) / 2);
  center_content(obj);
  tags::tag(obj, tags::Kind::widget);
  lv_obj_set_user_data(obj, ring.get());  // update_play_ring's; the draw handler owns it
  ring->glyph = is_large
                    ? internal::make_sized_icon(obj, kIconPlayArrow, &font_icon_ring, font_icon_ring.line_height, kColorOff)
                    : internal::make_medium_icon(obj, kIconPlayArrow, kColorOff);
  internal::on_event(obj, LV_EVENT_DRAW_MAIN_END, [ring](lv_event_t* e) { draw_ring(e, *ring); });
  internal::on_pressed_change(obj, [obj, ring](bool is_pressed) {
    apply_glyph(*ring, is_pressed);
    lv_obj_invalidate(obj);
  });
  apply_glyph(*ring, false);
  return obj;
}

void update_play_ring(lv_obj_t* obj, int32_t position_permille, bool is_playing, bool is_enabled) {
  Ring& ring = *static_cast<Ring*>(lv_obj_get_user_data(obj));
  const int32_t permille = std::clamp<int32_t>(position_permille, 0, 1000);
  set_clickable(obj, is_enabled);
  if (ring.permille == permille && ring.is_playing == is_playing && ring.is_enabled == is_enabled) return;
  ring.permille = permille;
  ring.is_playing = is_playing;
  ring.is_enabled = is_enabled;
  apply_glyph(ring, lv_obj_has_state(obj, LV_STATE_PRESSED));
  lv_obj_invalidate(obj);
}

lv_obj_t* make_skip_button(lv_obj_t* parent, bool is_next, bool is_large, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, is_large ? kLargeSkipPx : kSmallSkipWidthPx, is_large ? kLargeSkipPx : size(Size::touch));
  if (!is_large) lv_obj_set_ext_click_area(button, (kMinTouchPx - kSmallSkipWidthPx) / 2);
  lv_obj_set_style_bg_color(button, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  center_content(button);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  const char* glyph = is_next ? kIconSkipNext : kIconSkipPrevious;
  if (is_large) {
    lv_obj_t* icon_label = internal::make_sized_icon(button, glyph, &font_icon, size(Size::icon), kColorLabel);
    lv_obj_set_style_pad_top(icon_label, (size(Size::icon) - font_icon.line_height) / 2, 0);
  } else {
    internal::make_medium_icon(button, glyph, kColorLabel);
  }
  internal::set_on_enabled_tap(button, std::move(on_tap));
  return button;
}

void set_skip_button_enabled(lv_obj_t* button, bool is_enabled) {
  set_clickable(button, is_enabled);
  lv_obj_set_style_text_color(lv_obj_get_child(button, 0), is_enabled ? kColorLabel : kColorOff, 0);
}

lv_obj_t* make_level_bars(lv_obj_t* parent) {
  lv_obj_t* bars = internal::make_box(parent);
  lv_obj_set_height(bars, kBarsHeightPx);
  lv_obj_set_flex_flow(bars, LV_FLEX_FLOW_ROW);
  // The bars stand on the box's foot, whatever the tallest is.
  lv_obj_set_flex_align(bars, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(bars, kBarGapPx, 0);
  tags::tag(bars, tags::Kind::widget);
  for (size_t index = 0; index < kPlayingBarPx.size(); ++index) {
    lv_obj_t* bar = internal::make_box(bars);
    lv_obj_set_width(bar, kBarWidthPx);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  }
  update_level_bars(bars, false);
  return bars;
}

void update_level_bars(lv_obj_t* bars, bool is_playing) {
  for (size_t index = 0; index < kPlayingBarPx.size(); ++index) {
    lv_obj_t* bar = lv_obj_get_child(bars, static_cast<int32_t>(index));
    lv_obj_set_height(bar, is_playing ? kPlayingBarPx[index] : kPausedBarPx);
    lv_obj_set_style_bg_color(bar, is_playing ? kColorAccentText : kColorSecondaryLabel, 0);
  }
}

}  // namespace ui_kit
