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
  lv_obj_set_style_text_font(screen, &font_item, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  return screen;
}

lv_obj_t* make_scroll_column(lv_obj_t* parent) {
  lv_obj_t* column = stack(parent, Gap::between_cards);
  // Clickable so a finger scrolls it from anywhere: LVGL looks for what to scroll from the object pressed, and a row
  // that takes no tap is never that.
  lv_obj_add_flag(column, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_scroll_dir(column, LV_DIR_VER);
  // The thumb shows whenever the column is taller than the screen: 2 px in `off`, 8 px from the screen's right edge
  // (x 470..471).
  lv_obj_set_scrollbar_mode(column, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_width(column, kSpace2, LV_PART_SCROLLBAR);
  lv_obj_set_style_pad_right(column, kSpace8, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(column, kColorOff, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(column, LV_OPA_COVER, LV_PART_SCROLLBAR);
  lv_obj_set_style_radius(column, 0, LV_PART_SCROLLBAR);
  lv_obj_set_size(column, LV_PCT(100), LV_PCT(100));
  set_inset_sides(column, Inset::screen);
  set_edges(column, Gap::under_bar, Gap::under_bar);
  return column;
}

}  // namespace ui_kit
