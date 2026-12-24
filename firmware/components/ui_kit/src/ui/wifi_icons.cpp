// add_wifi_row_icons: the padlock and the signal fan of a Wi-Fi list row, both drawn.
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kWifiIconWidth = 26;
constexpr int32_t kWifiIconHeight = 22;
constexpr int32_t kFanStroke = 3;
constexpr int32_t kLockWidth = 14;
constexpr int32_t kLockBodyHeight = 11;
constexpr int32_t kShackleRadius = 4;
constexpr int32_t kFanParts = 3;  // the dot and two arcs
constexpr int32_t kFanDotRadius = 3;
constexpr int32_t kListFanArcStep = 8;  // the Wi-Fi list's fan: arcs of radius 11 and 19 (26 wide)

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

// The Wi-Fi list's fan: bars (the event's user data) lit in the label colour, the rest in off.
void draw_fan(lv_event_t* e) {
  const auto bars = static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  draw_fan_parts(e, bars, {kColorLabel, kColorOff, kListFanArcStep});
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
  rect.bg_color = kColorSecondaryLabel;
  rect.bg_opa = LV_OPA_COVER;
  rect.radius = 0;
  lv_draw_rect(lv_event_get_layer(e), &rect, &body);
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.center = {middle_x, body.y1};
  arc.radius = kShackleRadius + 1;
  arc.width = 2;
  arc.start_angle = 180;
  arc.end_angle = 360;
  arc.color = kColorSecondaryLabel;
  lv_draw_arc(lv_event_get_layer(e), &arc);
}

lv_obj_t* make_drawn_icon(lv_obj_t* row, int32_t width, lv_event_cb_t draw, intptr_t value) {
  lv_obj_t* drawn = internal::make_box(row);
  lv_obj_set_size(drawn, width, kWifiIconHeight);
  lv_obj_add_event_cb(drawn, draw, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(value));
  tags::tag(drawn, tags::Kind::icon).icon_px = kWifiIconHeight;
  return drawn;
}

}  // namespace

void add_wifi_row_icons(lv_obj_t* row, bool is_locked, int32_t bars) {
  if (is_locked) make_drawn_icon(row, kLockWidth, draw_lock, 0);
  make_drawn_icon(row, kWifiIconWidth, draw_fan, bars);
}

}  // namespace ui_kit
