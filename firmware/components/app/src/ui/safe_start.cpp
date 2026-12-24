// open_safe_start: an error symbol, what happened (heading) and that the settings are safe (body), and the one
// thing to do, "Starta igen", in the footer (the layout of setup's last screen).
#include "app/ui/safe_start_view.h"

#include "copy/copy.h"
#include "lvgl.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"

namespace app {

void open_safe_start(const SafeStartView& view, std::function<void()> on_retry) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* column = ui_kit::stack(screen, ui_kit::Gap::in_group);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::set_inset_sides(column, ui_kit::Inset::card);

  ui_kit::icon_large(column, ui_kit::kIconError, ui_kit::Tone::quiet);
  lv_obj_t* message = ui_kit::make_paragraph(column, ui_kit::to_bilingual(copy::CopyId::safe_start, view.language),
                                             ui_kit::Role::heading);
  lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_t* detail = ui_kit::make_paragraph(column, ui_kit::to_bilingual(copy::CopyId::safe_start_detail, view.language),
                                            ui_kit::Role::quiet);
  lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t* footer = ui_kit::stack(screen, ui_kit::Gap::paragraph);
  ui_kit::set_inset_sides(footer, ui_kit::Inset::screen);
  ui_kit::set_edges(footer, ui_kit::Gap::paragraph, ui_kit::Gap::between_cards);
  ui_kit::make_button(footer, ui_kit::to_bilingual(copy::CopyId::safe_start_retry, view.language),
                      ui_kit::ButtonStyle::filled, std::move(on_retry));
  lv_screen_load(screen);
}

}  // namespace app
