// open_safe_start: the can't-join layout without a header: the status bar (no clock, no status word), what happened
// (title), that the settings are safe (body), and the one thing to do, "Start again" (button), all left aligned.
#include "app/ui/safe_start_view.h"

#include "copy/copy.h"
#include "lvgl.h"
#include "ui_kit/widgets.h"

namespace app {

void open_safe_start(const SafeStartView& view, std::function<void()> on_retry) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  ui_kit::make_status_line(screen);
  lv_obj_t* column = ui_kit::stack(screen, ui_kit::Gap::between_cards);
  lv_obj_set_flex_grow(column, 1);
  ui_kit::set_inset_sides(column, ui_kit::Inset::screen);
  ui_kit::set_edges(column, ui_kit::Gap::between_cards, ui_kit::Gap::under_bar);

  ui_kit::paragraph(column, ui_kit::Role::title, copy::get_copy(copy::CopyId::safe_start, view.language.primary));
  lv_obj_t* detail =
      ui_kit::paragraph(column, ui_kit::Role::body, copy::get_copy(copy::CopyId::safe_start_detail, view.language.primary));
  ui_kit::set_gap_before(detail, ui_kit::Gap::under_header);
  lv_obj_t* button = ui_kit::make_button(column, ui_kit::to_bilingual(copy::CopyId::safe_start_retry, view.language),
                                         ui_kit::ButtonStyle::filled, std::move(on_retry));
  ui_kit::set_gap_before(button, ui_kit::Gap::between_groups);
  lv_screen_load(screen);
}

}  // namespace app
