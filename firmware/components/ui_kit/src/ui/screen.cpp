// make_screen, make_scroll_column.
#include "ui_kit/fonts.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

uint32_t screens_made = 0;

}  // namespace

uint32_t count_screens_made() { return screens_made; }

lv_obj_t* make_screen() {
  ++screens_made;
  lv_obj_t* screen = lv_obj_create(nullptr);
  lv_obj_remove_style_all(screen);
  lv_obj_set_style_bg_color(screen, kColorBackground, 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(screen, kColorLabel, 0);
  lv_obj_set_style_text_font(screen, &font_body, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  return screen;
}

lv_obj_t* make_scroll_column(lv_obj_t* parent) {
  lv_obj_t* column = stack(parent, Gap::between_cards);
  lv_obj_add_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(column, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(column, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_size(column, LV_PCT(100), LV_PCT(100));
  set_inset_sides(column, Inset::screen);
  set_edges(column, Gap::under_bar, Gap::under_bar);
  return column;
}

}  // namespace ui_kit
