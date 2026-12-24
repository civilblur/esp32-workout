// make_cut_frame: a 1 px outline with its top-right corner cut at 45 degrees (DESIGN-LANGUAGE "Cut corners").
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kCutPx = kSpace16;

void fill(lv_layer_t* layer, int32_t x1, int32_t y1, int32_t x2, int32_t y2, lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  const lv_area_t area{x1, y1, x2, y2};
  lv_draw_rect(layer, &dsc, &area);
}

// Over the children (a header's pressed fill reaches the corner): the corner in the background colour, a row at a time,
// then the outline, its diagonal a pixel a row (crisp: no anti-aliasing to band on the panel).
void draw_frame(lv_event_t* e) {
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t a;
  lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_current_target(e)), &a);
  for (int32_t row = 0; row < kCutPx; ++row) {
    const int32_t edge = a.x2 - kCutPx + row;  // the diagonal's pixel in this row
    fill(layer, edge + 1, a.y1 + row, a.x2, a.y1 + row, kColorBackground);
    fill(layer, edge, a.y1 + row, edge, a.y1 + row, kColorSeparator);
  }
  fill(layer, a.x1, a.y1, a.x2 - kCutPx, a.y1, kColorSeparator);
  fill(layer, a.x2, a.y1 + kCutPx, a.x2, a.y2, kColorSeparator);
  fill(layer, a.x1, a.y2, a.x2, a.y2, kColorSeparator);
  fill(layer, a.x1, a.y1, a.x1, a.y2, kColorSeparator);
}

}  // namespace

lv_obj_t* make_cut_frame(lv_obj_t* parent) {
  lv_obj_t* frame = stack(parent, Gap::in_group);
  lv_obj_set_height(frame, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(frame, kColorBackground, 0);
  lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_ver(frame, kSpace12, 0);
  lv_obj_set_style_pad_hor(frame, kSpace16, 0);
  lv_obj_add_event_cb(frame, draw_frame, LV_EVENT_DRAW_POST, nullptr);
  return frame;
}

}  // namespace ui_kit
