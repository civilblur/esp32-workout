// open_wifi_unusable: a plain message for a network the board can't use (F4): the Wi-Fi-off icon, what is wrong in
// one sentence, what to do about it in another, and one button back to the list.
#include "setup/setup_parts.h"
#include "setup/setup_views.h"
#include "ui_kit/icons.h"

namespace setup {

using copy::CopyId;

void open_wifi_unusable(const WifiUnusableView& view, std::function<void()> on_back,
                        std::function<void()> on_choose_network) {
  const bool is_5ghz = view.problem == WifiProblem::only_5ghz;
  const ui_kit::Page page = parts::make_setup_page({}, view.language, std::move(on_back), true);
  lv_obj_t* block = ui_kit::stack(page.column, ui_kit::Gap::in_group);
  lv_obj_set_flex_grow(block, 1);
  lv_obj_set_flex_align(block, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  const bool is_cant_join = view.problem == WifiProblem::cant_join;
  const ui_kit::BilingualText title =
      is_5ghz ? ui_kit::to_bilingual(CopyId::wifi_not_listed, view.language)
              : (view.network_name.empty() ? ui_kit::to_bilingual(CopyId::wifi_cant_join_unnamed, view.language)
                                           : parts::to_bilingual(CopyId::wifi_cant_join, view.language, view.network_name));
  const CopyId detail_id =
      is_5ghz ? CopyId::wifi_5ghz_detail : (is_cant_join ? CopyId::wifi_cant_join_detail : CopyId::wifi_enterprise_detail);
  // The page's subject as a picture above its title.
  ui_kit::icon_large(block, ui_kit::kIconWifiOff);
  lv_obj_t* heading = ui_kit::make_paragraph(block, title, ui_kit::Role::heading);
  lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t* detail = ui_kit::make_paragraph(block, ui_kit::to_bilingual(detail_id, view.language), ui_kit::Role::body);
  ui_kit::set_gap_before(detail, ui_kit::Gap::between_cards);
  lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);

  // The enterprise network's heading and detail say it; the button says what to do.
  if (is_5ghz) {
    lv_obj_t* fix = ui_kit::make_paragraph(block, ui_kit::to_bilingual(CopyId::wifi_5ghz_fix, view.language),
                                           ui_kit::Role::quiet);
    ui_kit::set_gap_before(fix, ui_kit::Gap::between_cards);
    lv_obj_set_style_text_align(fix, LV_TEXT_ALIGN_CENTER, 0);
  }

  parts::add_main_button(page, ui_kit::to_bilingual(CopyId::choose_network, view.language),
                         std::move(on_choose_network));
  lv_screen_load(page.screen);
}

}  // namespace setup
