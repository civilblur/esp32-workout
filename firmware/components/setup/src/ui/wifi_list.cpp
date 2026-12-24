// open_wifi_list: iOS's Wi-Fi list. A header "Välj ditt nätverk", one row per network (name, lock, signal fan), and
// below it "Ser du inte ditt nätverk?" for the networks the board can't hear (5 GHz only, F4). Tapping a network is
// the screen's one action; in setup, once a network is joined, "Fortsätt" at the bottom goes on.
#include <memory>

#include "setup/setup_parts.h"
#include "setup/setup_views.h"
#include "ui_kit/icons.h"

namespace setup {
namespace {

using copy::CopyId;

}  // namespace

void open_wifi_list(const WifiListView& view, std::function<void()> on_back, std::function<void(size_t)> on_choose,
                    std::function<void()> on_not_listed, std::function<void()> on_joined,
                    std::function<void()> on_continue) {
  const bool has_continue = view.joined.has_value() && static_cast<bool>(on_continue);
  const ui_kit::Page page = parts::make_setup_page(ui_kit::to_bilingual(CopyId::setup_wifi_title, view.language),
                                                   view.language, std::move(on_back), has_continue);
  if (view.joined) {
    // Settings: the network the user is on, with the check icon (the glossary's "Wi-Fi connected"), above the scan.
    lv_obj_t* joined_list = ui_kit::make_grouped_list(page.column);
    lv_obj_t* joined_row =
        ui_kit::add_list_row(joined_list, parts::as_is(view.joined->name), "", false, std::move(on_joined));
    ui_kit::set_row_title_sl_text(joined_row);  // the network's name
    ui_kit::add_row_icon(joined_row, ui_kit::kIconCheck);
    ui_kit::add_wifi_row_icons(joined_row, view.joined->is_locked, view.joined->signal_bars);
  }
  lv_obj_t* section = ui_kit::stack(page.column, ui_kit::Gap::tight);
  lv_obj_t* header_row = ui_kit::line(section, ui_kit::Gap::in_line);
  lv_obj_set_width(header_row, LV_PCT(100));
  lv_obj_t* header = ui_kit::make_section_header(header_row, ui_kit::to_bilingual(CopyId::wifi_choose, view.language));
  lv_obj_set_flex_grow(header, 1);
  lv_obj_set_width(header, 0);
  if (view.is_scanning || view.is_joining) ui_kit::make_spinner(header_row, ui_kit::SpinnerSize::small);

  // An open network that did not join: said above the list, the list stays to choose again.
  if (view.failed_network) {
    lv_obj_t* failed = parts::make_message_state(
        section, ui_kit::kIconError, parts::to_bilingual(CopyId::wifi_cant_join, view.language, *view.failed_network));
    lv_obj_set_flex_grow(failed, 0);
  }

  // A scan that has heard nothing yet: the setup lists' "nothing here" message where the list would be (the spinner
  // goes on while it looks); "Ser du inte ditt nätverk?" stays.
  if (view.is_empty_scan && view.networks.empty()) {
    lv_obj_t* none =
        parts::make_message_state(section, nullptr, ui_kit::to_bilingual(CopyId::wifi_none_found, view.language));
    lv_obj_set_flex_grow(none, 0);  // the section is as tall as its content
  }
  auto shared_on_choose = std::make_shared<std::function<void(size_t)>>(std::move(on_choose));
  if (!view.networks.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(section);
    for (size_t index = 0; index < view.networks.size(); ++index) {
      const WifiNetwork& network = view.networks[index];
      lv_obj_t* row = ui_kit::add_list_row(list, parts::as_is(network.name), "", false, [shared_on_choose, index] {
        if (*shared_on_choose) (*shared_on_choose)(index);
      });
      ui_kit::set_row_title_sl_text(row);  // the network's name
      ui_kit::add_wifi_row_icons(row, network.is_locked, network.signal_bars);
    }
  }

  lv_obj_t* other = ui_kit::make_grouped_list(page.column);
  ui_kit::add_list_row(other, ui_kit::to_bilingual(CopyId::wifi_not_listed, view.language), "", true,
                       std::move(on_not_listed));
  if (has_continue) {
    parts::add_main_button(page, ui_kit::to_bilingual(CopyId::continue_button, view.language), std::move(on_continue));
  }
  lv_screen_load(page.screen);
}

}  // namespace setup
