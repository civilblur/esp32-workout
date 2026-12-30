// make_volume_bar, update_volume_bar: see ui_kit/widgets.h.
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSegmentCount = 24;
constexpr int32_t kSegmentGapPx = 3;
constexpr int32_t kFirstSegmentPx = 6;  // each next one is 1 px taller
constexpr int32_t kFootPx = 10;         // under the segments

struct Volume {
  int32_t pct = 0;                // the value given
  std::optional<int32_t> picked;  // under the finger
  bool is_enabled = false;
  bool is_readout = false;  // disabled, its level shown dim
  std::function<void(int32_t)> on_change;
};

void draw_segments(lv_event_t* e, const Volume& volume) {
  auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const int32_t pitch = lv_area_get_width(&area) + kSegmentGapPx;  // over kSegmentCount segments
  const bool is_shown = volume.is_enabled || volume.is_readout;
  const int32_t lit = is_shown ? (volume.picked.value_or(volume.pct) * kSegmentCount + 50) / 100 : 0;
  const lv_color_t lit_color = volume.is_enabled ? kColorLabel : kColorSecondaryLabel;
  const int32_t bottom = area.y2 - kFootPx;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  for (int32_t index = 0; index < kSegmentCount; ++index) {
    const lv_area_t segment{area.x1 + index * pitch / kSegmentCount, bottom - (kFirstSegmentPx + index) + 1,
                            area.x1 + (index + 1) * pitch / kSegmentCount - kSegmentGapPx - 1, bottom};
    dsc.bg_color = index < lit ? lit_color : kColorOff;
    lv_draw_rect(lv_event_get_layer(e), &dsc, &segment);
  }
}

// The value at the finger: 0 at the bar's left end, 100 at its right.
void pick(lv_obj_t* obj, Volume& volume) {
  lv_indev_t* indev = lv_indev_active();
  if (indev == nullptr || !volume.is_enabled) return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const int32_t span = std::max<int32_t>(lv_area_get_width(&area) - 1, 1);
  const int32_t along = std::clamp<int32_t>(point.x - area.x1, 0, span);
  volume.picked = (along * 100 + span / 2) / span;
  lv_obj_invalidate(obj);
}

}  // namespace

lv_obj_t* make_volume_bar(lv_obj_t* parent, std::function<void(int32_t pct)> on_change) {
  auto volume = std::make_shared<Volume>();
  volume->on_change = std::move(on_change);
  lv_obj_t* obj = internal::make_box(parent);
  lv_obj_set_size(obj, LV_PCT(100), size(Size::control));
  lv_obj_set_ext_click_area(obj, (size(Size::touch) - size(Size::control)) / 2);
  tags::tag(obj, tags::Kind::widget);
  lv_obj_set_user_data(obj, volume.get());  // update_volume_bar's; the draw handler owns it
  internal::on_event(obj, LV_EVENT_DRAW_MAIN_END, [volume](lv_event_t* e) { draw_segments(e, *volume); });
  internal::on_event(obj, LV_EVENT_PRESSED, [obj, volume](lv_event_t*) { pick(obj, *volume); });
  internal::on_event(obj, LV_EVENT_PRESSING, [obj, volume](lv_event_t*) { pick(obj, *volume); });
  internal::on_event(obj, LV_EVENT_PRESS_LOST, [obj, volume](lv_event_t*) {
    volume->picked.reset();
    lv_obj_invalidate(obj);
  });
  // The finger lifts: a tap's and a drag's end alike (a drag sends no click).
  internal::on_event(obj, LV_EVENT_RELEASED, [volume](lv_event_t*) {
    if (!volume->picked) return;
    const int32_t pct = *volume->picked;
    volume->picked.reset();
    volume->pct = pct;  // shown until the source says otherwise
    const std::function<void(int32_t)> call = volume->on_change;
    if (call) call(pct);  // may delete the bar: nothing is touched after
  });
  return obj;
}

void update_volume_bar(lv_obj_t* obj, int32_t pct, bool is_enabled, bool is_readout) {
  Volume& volume = *static_cast<Volume*>(lv_obj_get_user_data(obj));
  const int32_t clamped = std::clamp<int32_t>(pct, 0, 100);
  if (is_enabled) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    volume.picked.reset();
  }
  is_readout = is_readout && !is_enabled;
  if (volume.pct == clamped && volume.is_enabled == is_enabled && volume.is_readout == is_readout) return;
  volume.pct = clamped;
  volume.is_enabled = is_enabled;
  volume.is_readout = is_readout;
  lv_obj_invalidate(obj);
}

}  // namespace ui_kit
