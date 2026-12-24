// open_wifi_page: see settings/ui/wifi_page.h.
#include "settings/ui/wifi_page.h"

#include <utility>

#include "ui_kit/widgets.h"

namespace settings::ui {
namespace {

// A section: its label and a ruled list to fill.
lv_obj_t* add_section(lv_obj_t* column, const std::string& label) {
  ui_kit::make_section_header(column, {label, {}});
  return ui_kit::make_grouped_list(column);
}

// A network's row: its name as given, cut with "…" when too long.
lv_obj_t* add_network_row(lv_obj_t* list, const std::string& name, std::function<void()> on_tap) {
  lv_obj_t* row = ui_kit::add_list_row(list, {name, {}}, {}, false, std::move(on_tap));
  ui_kit::set_row_title_sl_text(row);
  return row;
}

}  // namespace

WifiPage open_wifi_page(const WifiView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  WifiPage page{.screen = made.screen, .column = made.column};
  if (!view.notice.empty()) ui_kit::paragraph(page.column, ui_kit::Role::body, view.notice, ui_kit::Tone::warn);
  if (!view.joined.empty()) {
    page.joined_row = add_network_row(add_section(page.column, view.joined_label), view.joined, view.on_joined_tap);
  }
  if (!view.saved.empty()) {
    lv_obj_t* list = add_section(page.column, view.saved_label);
    for (const WifiSavedRow& saved : view.saved) {
      lv_obj_t* row = add_network_row(list, saved.name, saved.on_tap);
      if (saved.is_joining) ui_kit::set_row_trailing_text(row, view.joining_word);
    }
  }
  lv_obj_t* button = ui_kit::make_button(page.column, {view.join_another, {}}, ui_kit::ButtonStyle::plain,
                                         view.on_join_another);
  ui_kit::set_gap_before(button, ui_kit::Gap::between_groups);
  lv_screen_load(page.screen);
  return page;
}

}  // namespace settings::ui
