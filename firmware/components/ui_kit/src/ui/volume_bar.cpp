// make_volume_steps, update_volume_steps: see ui_kit/widgets.h.
#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSegmentCount = 10;  // one per 10 %, Home Assistant's default step
constexpr int32_t kSegmentGapPx = kSpace4;
constexpr int32_t kSegmentHeightPx = kSpace12;
constexpr int32_t kValueWidthPx = 56;  // "Muted", "100 %"

struct Level {
  int32_t lit = 0;
  bool is_dim = false;
};

void draw_segments(lv_event_t* e, const Level& level) {
  auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const int32_t pitch = lv_area_get_width(&area) + kSegmentGapPx;  // over kSegmentCount segments
  const int32_t top = area.y1 + (lv_area_get_height(&area) - kSegmentHeightPx) / 2;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  for (int32_t index = 0; index < kSegmentCount; ++index) {
    const lv_area_t segment{area.x1 + index * pitch / kSegmentCount, top,
                            area.x1 + (index + 1) * pitch / kSegmentCount - kSegmentGapPx - 1,
                            top + kSegmentHeightPx - 1};
    const bool is_lit = index < level.lit;
    dsc.bg_opa = is_lit ? LV_OPA_COVER : LV_OPA_TRANSP;
    dsc.bg_color = level.is_dim ? kColorSecondaryLabel : kColorLabel;
    dsc.border_width = is_lit ? 0 : kSeparatorPx;
    dsc.border_color = kColorOff;
    lv_draw_rect(lv_event_get_layer(e), &dsc, &segment);
  }
}

// − or +: a stepper's button (Size::control, touched over 48), one step a tap, no repeat while held (NERV OS's taps).
lv_obj_t* make_step(lv_obj_t* parent, const char* glyph, std::function<void()> on_step) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, size(Size::control), size(Size::control));
  lv_obj_set_ext_click_area(button, (kMinTouchPx - size(Size::control)) / 2);
  lv_obj_set_style_border_width(button, kSeparatorPx, 0);
  lv_obj_set_style_bg_color(button, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  internal::make_medium_icon(button, glyph, kColorLabel);
  internal::on_event(button, LV_EVENT_CLICKED, [button, on_step](lv_event_t*) {
    if (lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE) && on_step) on_step();
  });
  return button;
}

void set_step_enabled(lv_obj_t* button, bool is_enabled) {
  lv_obj_set_style_border_color(button, is_enabled ? kColorSeparator : kColorOff, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(button, 0), is_enabled ? kColorLabel : kColorOff, 0);
  if (is_enabled) {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_state(button, LV_STATE_PRESSED);
  }
}

}  // namespace

lv_obj_t* make_volume_steps(lv_obj_t* parent, std::function<void()> on_down, std::function<void()> on_up) {
  lv_obj_t* row = internal::make_box(parent);
  lv_obj_set_size(row, LV_PCT(100), kMinTouchPx);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, kSpace12, 0);
  lv_obj_set_style_pad_hor(row, (kMinTouchPx - size(Size::control)) / 2, 0);
  tags::tag(row, tags::Kind::widget).is_whole = true;
  make_step(row, kIconRemove, std::move(on_down));
  auto level = std::make_shared<Level>();
  lv_obj_t* segments = internal::make_box(row);
  lv_obj_set_size(segments, 0, size(Size::control));
  lv_obj_set_flex_grow(segments, 1);
  lv_obj_set_user_data(segments, level.get());  // update_volume_steps'; the draw handler owns it
  internal::on_event(segments, LV_EVENT_DRAW_MAIN_END, [level](lv_event_t* e) { draw_segments(e, *level); });
  lv_obj_t* value = text(row, Role::body, {});
  lv_obj_set_width(value, kValueWidthPx);
  lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
  make_step(row, kIconAdd, std::move(on_up));
  return row;
}

void update_volume_steps(lv_obj_t* steps, int32_t lit, bool is_dim, std::string_view value, Tone value_tone,
                         bool can_step) {
  lv_obj_t* segments = lv_obj_get_child(steps, 1);
  Level& level = *static_cast<Level*>(lv_obj_get_user_data(segments));
  const int32_t clamped = std::clamp<int32_t>(lit, 0, kSegmentCount);
  if (level.lit != clamped || level.is_dim != is_dim) {
    level.lit = clamped;
    level.is_dim = is_dim;
    lv_obj_invalidate(segments);
  }
  lv_obj_t* label = lv_obj_get_child(steps, 2);
  set_text(label, std::string(value));
  set_tone(label, value_tone);
  set_step_enabled(lv_obj_get_child(steps, 0), can_step);
  set_step_enabled(lv_obj_get_child(steps, 3), can_step);
}

}  // namespace ui_kit
