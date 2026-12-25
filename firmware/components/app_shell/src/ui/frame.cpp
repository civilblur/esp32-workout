// make_frame: status bar (the clock), content area, tab bar.
//
// Object tree (the getters below rely on it):
//   screen ─┬─ status bar ─┬─ clock (empty while the clock is not set)
//           │              ├─ status word
//           │              └─ session pill (only once one was shown)
//           ├─ content
//           └─ tab bar
#include "app_shell/frame.h"

#include <array>
#include <string>

#include "app_shell/model/app_tabs.h"
#include "copy/copy.h"
#include "ui_kit/widgets.h"

namespace app_shell {
namespace {

ui_kit::TabGlyph get_tab_glyph(AppTab tab) {
  switch (tab) {
    case AppTab::home:
      return ui_kit::TabGlyph::home;
    case AppTab::routines:
      return ui_kit::TabGlyph::routines;
    case AppTab::stats:
      return ui_kit::TabGlyph::stats;
    case AppTab::music:
      return ui_kit::TabGlyph::music;
    case AppTab::settings:
      return ui_kit::TabGlyph::settings;
  }
  return ui_kit::TabGlyph::none;
}

}  // namespace

lv_obj_t* make_frame(const FrameView& view) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* bar = ui_kit::make_status_line(screen);
  ui_kit::set_status_clock(bar, view.clock_text);
  ui_kit::set_status_word(bar, view.status_word);
  ui_kit::set_status_pill(bar, view.running_text, view.on_running);

  // The content: Inset::screen at the sides, under_header below the status bar, under_bar above the tab bar.
  lv_obj_t* content = ui_kit::stack(screen, ui_kit::Gap::between_cards);
  lv_obj_set_flex_grow(content, 1);
  ui_kit::set_inset_sides(content, ui_kit::Inset::screen);
  ui_kit::set_edges(content, ui_kit::Gap::under_header, ui_kit::Gap::under_bar);

  make_app_tab_bar(screen, view.selected_tab, view.on_tab);
  return content;
}

void set_content_scrolls(lv_obj_t* content) {
  lv_obj_add_flag(content, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(content, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scroll_dir(content, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_OFF);
}

lv_obj_t* make_app_tab_bar(lv_obj_t* parent, AppTab selected, const std::function<void(AppTab)>& on_tab) {
  const auto specs = get_app_tabs();
  std::array<ui_kit::TabItem, 5> tabs;
  int32_t selected_index = 0;
  for (size_t index = 0; index < specs.size(); ++index) {
    const AppTab tab = specs[index].tab;
    ui_kit::TabItem& item = tabs[index];
    item.label.primary = std::string(copy::get_copy(specs[index].label, copy::Language::en));
    if (on_tab) item.on_tap = [on_tab, tab] { on_tab(tab); };
    item.glyph = get_tab_glyph(tab);
    if (tab == selected) selected_index = static_cast<int32_t>(index);
  }
  return ui_kit::make_tab_bar(parent, tabs, selected_index);
}

lv_obj_t* get_frame_tab_bar(lv_obj_t* content) { return lv_obj_get_child(lv_obj_get_parent(content), 2); }

std::string get_frame_key(const FrameView& view) { return std::to_string(static_cast<int32_t>(view.selected_tab)); }

bool update_frame(lv_obj_t* content, const FrameView& view) {
  lv_obj_t* bar = lv_obj_get_child(lv_obj_get_parent(content), 0);
  if (!ui_kit::set_status_clock(bar, view.clock_text)) return false;
  if (!ui_kit::set_status_word(bar, view.status_word)) return false;  // before the pill: it takes the room left
  ui_kit::set_status_pill(bar, view.running_text, view.on_running);
  return true;
}

}  // namespace app_shell
