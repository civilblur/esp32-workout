#pragma once
// The frame every tab screen sits in: the status bar (the clock in the middle), the tab's content in the middle, and
// the five-tab bar at the bottom (home, routines, stats, music, settings; model/app_tabs.h).
#include <functional>
#include <string>

#include "app_shell/model/app_tabs.h"
#include "lvgl.h"

namespace app_shell {

struct FrameView {
  std::string clock_text;  // "07:31"; empty while the clock is not set: no time is shown then
  AppTab selected_tab = AppTab::home;
  std::function<void(AppTab)> on_tab;  // empty: the tabs are not tappable
  std::string status_word;             // the status bar's right-hand word (GLOSSARY "Status word"); empty: none
  std::string running_text;            // the session pill (GLOSSARY) in the status bar; empty: none
  std::function<void()> on_running;    // a tap on the pill
};

// Builds a new screen (not loaded: lv_screen_load(lv_obj_get_screen(content))) with the status bar, an empty content
// area and the tab bar, and returns the content area: full width, filling the height between the bar and the tab bar.
lv_obj_t* make_frame(const FrameView& view);

// Makes the frame's content a vertical scroll list: no scroll bar, no elastic pull past its ends.
void set_content_scrolls(lv_obj_t* content);

// The app's tab bar, with selected in the accent colour. Empty on_tab: the tabs are not tappable.
lv_obj_t* make_app_tab_bar(lv_obj_t* parent, AppTab selected, const std::function<void(AppTab)>& on_tab);

// What of view a frame on show cannot take in place (whether a clock shows, the tab): an equal key, and update_frame
// sets the clock line, the status word and the pill.
std::string get_frame_key(const FrameView& view);
// Sets the frame around content (made by make_frame from a view with the same key) to view's clock, status word and
// pill, only what differs. False when the status bar's parts don't match: build the screen again.
bool update_frame(lv_obj_t* content, const FrameView& view);

// The frame's tab bar, found from its content area (for layout checks: nothing may reach below its top).
lv_obj_t* get_frame_tab_bar(lv_obj_t* content);

}  // namespace app_shell
