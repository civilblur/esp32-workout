// make_spinner.
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSpinnerSmallPx = 16;
constexpr int32_t kSpinnerLargePx = 16;  // one size: 16 px (the large one is no longer drawn)
constexpr int32_t kSpinnerArcPx = 2;
constexpr uint32_t kSpinnerTurnMs = 1000;
constexpr int32_t kSpinnerArcDeg = 90;  // the arc that turns, on its track

}  // namespace

// The spinner's turn: a fixed arc on its track, rotated at one steady rate. LVGL's own
// lv_spinner grows and shrinks its arc and eases its start, so it looked as if it jumped back and started again; and
// its animation began at the same angle on every build, so a screen built again (a load state, a Wi-Fi scan) restarted
// it. The angle comes from the tick count instead: every spinner, new or old, stands where the clock puts it, so a
// rebuilt one carries on where the old one was.
namespace {
void turn_spinner(void* spinner, int32_t) {
  auto* arc = static_cast<lv_obj_t*>(spinner);
  const auto angle = static_cast<int32_t>((lv_tick_get() % kSpinnerTurnMs) * 360 / kSpinnerTurnMs);
  if (lv_arc_get_rotation(arc) != angle) lv_arc_set_rotation(arc, angle);
}
}  // namespace

lv_obj_t* make_spinner(lv_obj_t* parent, SpinnerSize spinner_size) {
  const int32_t size_px = spinner_size == SpinnerSize::small ? kSpinnerSmallPx : kSpinnerLargePx;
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
  // An arc of 2 px in the accent colour, no track.
  lv_obj_set_style_arc_opa(spinner, LV_OPA_TRANSP, 0);
  lv_obj_set_style_arc_width(spinner, kSpinnerArcPx, 0);
  lv_obj_set_style_arc_width(spinner, kSpinnerArcPx, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, kColorAccent, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(spinner, false, LV_PART_INDICATOR);
  tags::tag(spinner, tags::Kind::icon).icon_px = size_px;
  return spinner;
}

}  // namespace ui_kit
