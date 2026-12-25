// make_page, set_header_title_sl_text, make_paragraph, make_section_footer.
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {

Page make_page(const BilingualText& title, std::function<void()> on_back, const BilingualText& back_label) {
  lv_obj_t* screen = make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  make_status_line(screen);  // no clock before the first join, no status word: those belong to the app frame
  lv_obj_t* header = make_nav_bar(screen, title, std::move(on_back), back_label);
  lv_obj_t* column = make_scroll_column(screen);
  set_edges(column, Gap::under_header, Gap::under_bar);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  return {screen, column, header};
}

void set_header_title_sl_text(lv_obj_t* header) {
  for (int32_t index = 0; index < static_cast<int32_t>(lv_obj_get_child_count(header)); ++index) {
    lv_obj_t* child = lv_obj_get_child(header, index);
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) lv_obj_add_flag(child, kSlTextFlag);
  }
}

void set_header_back_sl_text(lv_obj_t* header) {
  lv_obj_t* back = lv_obj_get_child(header, 0);
  lv_obj_t* words = lv_obj_get_child(back, 1);  // after the chevron: make_bilingual_label's box
  lv_obj_update_layout(header);
  const int32_t over = lv_obj_get_width(back) - lv_obj_get_content_width(header);
  if (over <= 0) return;
  const int32_t room = lv_obj_get_width(words) - over;
  const std::string text = lv_label_get_text(lv_obj_get_child(words, 0));
  lv_obj_delete(words);
  lv_obj_set_width(text_cut(back, Role::button, text), room);
}

lv_obj_t* make_paragraph(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone) {
  lv_obj_t* box = stack(parent, Gap::paragraph);
  if (!text.primary.empty()) paragraph(box, role, text.primary, tone);
  if (!text.secondary.empty()) paragraph(box, Role::label, text.secondary);
  return box;
}

lv_obj_t* make_section_footer(lv_obj_t* parent, const BilingualText& text) {
  lv_obj_t* footer = make_paragraph(parent, text, Role::label);
  set_inset_sides(footer, Inset::card);
  set_gap_before(footer, Gap::tight);
  tags::tag(footer, tags::get_tag(footer)->kind).is_section = true;  // the next section: between_sections after it
  return footer;
}

}  // namespace ui_kit
