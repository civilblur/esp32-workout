// open_wifi_list: the mockup's Wi-Fi list. The header "Wi-Fi" (no back: first run), the label "Choose your network"
// with a spinner at its right end while the radio looks or a saved network joins at boot, the networks as one ruled
// group (name, lock, signal fan), and "Don't see your network?" as a group of its own, always last. Tapping a network
// is the screen's one action; while an open network joins, no row responds and its row says "Joining…".
#include <memory>

#include "setup/setup_parts.h"
#include "setup/setup_views.h"

namespace setup {

using copy::CopyId;

void open_wifi_list(const WifiListView& view, std::function<void()> on_back, std::function<void(size_t)> on_choose,
                    std::function<void()> on_not_listed) {
  const ui_kit::Page page = parts::make_setup_page(ui_kit::to_bilingual(CopyId::setup_wifi_title, view.language),
                                                   view.language, std::move(on_back));
  lv_obj_t* column = page.column;

  lv_obj_t* label_line = ui_kit::line(column, ui_kit::Gap::in_line);
  lv_obj_set_width(label_line, LV_PCT(100));
  lv_obj_t* label = ui_kit::text(label_line, ui_kit::Role::label, parts::get_primary(CopyId::wifi_choose, view.language));
  lv_obj_set_flex_grow(label, 1);
  if (view.is_scanning || view.is_joining) ui_kit::make_spinner(label_line, ui_kit::SpinnerSize::small);

  std::vector<lv_obj_t*> rows;
  if (!view.networks.empty()) {
    auto shared_on_choose = std::make_shared<std::function<void(size_t)>>(std::move(on_choose));
    lv_obj_t* list = ui_kit::make_grouped_list(column);
    ui_kit::set_gap_before(list, ui_kit::Gap::tight);
    for (size_t index = 0; index < view.networks.size(); ++index) {
      const WifiNetwork& network = view.networks[index];
      lv_obj_t* row = ui_kit::add_list_row(list, parts::as_is(network.name), "", false, [shared_on_choose, index] {
        if (*shared_on_choose) (*shared_on_choose)(index);
      });
      ui_kit::set_row_title_sl_text(row);  // the network's name, as given
      if (view.joining_row && *view.joining_row == index) {
        ui_kit::set_row_trailing_text(row, parts::get_primary(CopyId::wifi_joining, view.language));
      } else {
        ui_kit::add_wifi_row_icons(row, network.is_locked, network.signal_bars);
      }
      rows.push_back(row);
    }
  } else if (view.is_empty_scan) {
    // A scan that has heard nothing: "No networks found" where the group would be.
    lv_obj_t* none = ui_kit::paragraph(column, ui_kit::Role::body, parts::get_primary(CopyId::wifi_none_found, view.language),
                                       ui_kit::Tone::quiet);
    ui_kit::set_gap_before(none, ui_kit::Gap::tight);
  }

  lv_obj_t* other = ui_kit::make_grouped_list(column);
  ui_kit::set_gap_before(other, ui_kit::Gap::between_groups);
  rows.push_back(ui_kit::add_list_row(other, ui_kit::to_bilingual(CopyId::wifi_not_listed, view.language), "", true,
                                      std::move(on_not_listed)));
  if (view.joining_row) {
    for (lv_obj_t* row : rows) ui_kit::set_row_enabled(row, false);
  }
  lv_screen_load(page.screen);
}

}  // namespace setup
