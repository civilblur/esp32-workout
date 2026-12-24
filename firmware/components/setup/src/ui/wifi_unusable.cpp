// open_wifi_unusable: two plain pages, left aligned under the header (nothing centred, no icon).
//  cant_join: the header's chevron goes back to the list and shows the network's name (as given); the title "Can't
//             join the network", what to check, and the one button TRY AGAIN.
//  only_5ghz: the header's "‹ BACK"; the title "Don't see your network?" and two sentences; no button.
#include "setup/setup_parts.h"
#include "setup/setup_views.h"

namespace setup {

using copy::CopyId;

void open_wifi_unusable(const WifiUnusableView& view, std::function<void()> on_back,
                        std::function<void()> on_try_again) {
  const bool is_5ghz = view.problem == WifiProblem::only_5ghz;
  // The network's name in the header's title spot (Role::item, never upper-cased); no name: "‹ BACK".
  const ui_kit::BilingualText header_title =
      is_5ghz ? ui_kit::BilingualText{} : parts::as_is(view.network_name);
  const ui_kit::Page page = parts::make_setup_page(header_title, view.language, std::move(on_back));
  ui_kit::set_header_title_sl_text(page.header);
  lv_obj_t* column = page.column;
  ui_kit::set_edges(column, ui_kit::Gap::between_cards, ui_kit::Gap::under_bar);

  const CopyId title_id = is_5ghz ? CopyId::wifi_not_listed : CopyId::wifi_cant_join_unnamed;
  const CopyId detail_id = is_5ghz ? CopyId::wifi_5ghz_detail : CopyId::wifi_cant_join_detail;
  ui_kit::paragraph(column, ui_kit::Role::title, parts::get_primary(title_id, view.language));
  lv_obj_t* detail = ui_kit::paragraph(column, ui_kit::Role::body, parts::get_primary(detail_id, view.language));
  ui_kit::set_gap_before(detail, ui_kit::Gap::under_header);

  if (is_5ghz) {
    lv_obj_t* fix = ui_kit::paragraph(column, ui_kit::Role::body, parts::get_primary(CopyId::wifi_5ghz_fix, view.language));
    ui_kit::set_gap_before(fix, ui_kit::Gap::between_cards);
  }
  if (on_try_again) {
    lv_obj_t* button = ui_kit::make_button(column, ui_kit::to_bilingual(CopyId::try_again, view.language),
                                           ui_kit::ButtonStyle::filled, std::move(on_try_again));
    ui_kit::set_gap_before(button, ui_kit::Gap::between_groups);
  }
  lv_screen_load(page.screen);
}

}  // namespace setup
