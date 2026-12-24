// make_page, make_paragraph, make_section_footer.
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {

Page make_page(const BilingualText& title, std::function<void()> on_back, const BilingualText& back_label,
               bool has_footer, const char* title_icon) {
  lv_obj_t* screen = make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  make_nav_bar(screen, title, std::move(on_back), back_label, title_icon);
  lv_obj_t* column = make_scroll_column(screen);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_t* footer = nullptr;
  if (has_footer) {
    footer = stack(screen, Gap::between_cards);
    set_inset_sides(footer, Inset::screen);
    lv_obj_set_style_pad_top(footer, gap(Gap::under_bar), 0);
    lv_obj_set_style_pad_bottom(footer, inset(Inset::screen), 0);
    // The toolbar edge: a hairline across the footer's top while the list goes on under it.
    internal::on_event(footer, LV_EVENT_DRAW_POST, [column](lv_event_t* e) {
      if (lv_obj_get_scroll_bottom(column) <= 0) return;
      lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
      lv_area_t coords;
      lv_obj_get_coords(target, &coords);
      lv_draw_rect_dsc_t dsc;
      lv_draw_rect_dsc_init(&dsc);
      dsc.bg_color = kColorSeparator;
      dsc.bg_opa = LV_OPA_COVER;
      const lv_area_t line{coords.x1, coords.y1, coords.x2, coords.y1 + kSeparatorPx - 1};
      lv_draw_rect(lv_event_get_layer(e), &dsc, &line);
    });
    internal::on_event(column, LV_EVENT_SCROLL, [footer](lv_event_t*) { lv_obj_invalidate(footer); });
  }
  return {screen, column, footer};
}

lv_obj_t* make_paragraph(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone) {
  lv_obj_t* box = stack(parent, Gap::paragraph);
  if (!text.primary.empty()) paragraph(box, role, text.primary, tone);
  if (!text.secondary.empty()) paragraph(box, Role::caption, text.secondary);
  return box;
}

lv_obj_t* make_section_footer(lv_obj_t* parent, const BilingualText& text) {
  lv_obj_t* footer = make_paragraph(parent, text, Role::caption);
  set_inset_sides(footer, Inset::card);
  set_gap_before(footer, Gap::tight);
  tags::tag(footer, tags::get_tag(footer)->kind).is_section = true;  // the next section: between_sections after it
  return footer;
}

}  // namespace ui_kit
