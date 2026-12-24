// make_line_badge: "● 17".
#include <algorithm>
#include <array>
#include <string>

#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kDotPerMille = 550;  // the dot is 55 % of the line box: about the height of the digits

}  // namespace

lv_obj_t* make_line_badge(lv_obj_t* parent, lv_color_t line_color, std::string_view number, Role role, Tone tone) {
  const int32_t dot_px = line_box(role) * kDotPerMille / 1000;
  lv_obj_t* badge = line(parent, Gap::tight);
  lv_obj_t* dot = internal::make_box(badge);
  lv_obj_set_size(dot, dot_px, dot_px);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, line_color, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  tags::tag(dot, tags::Kind::icon).icon_px = dot_px;
  set_layout_key(dot, "badge_dot");  // a badge shows as its number's text: the dot sits inside its line box
  if (!number.empty()) text(badge, role, number, tone);
  return badge;
}

}  // namespace ui_kit
