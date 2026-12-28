#pragma once
// The Home Assistant page (HomeAssistant.dc.html), built from its view (home_assistant/ui/ha_view.h): the login form,
// the two-factor step or the logged-in page, one screen per mode. open_ha_page builds a screen and loads it; its status
// bar is the screen's first child. A callback comes from inside the tapped object's own event: whatever it does to the
// page runs from a posted job. Nothing here logs; the password never reaches the page (the form shows dots for it).

#include <functional>

#include "home_assistant/ui/ha_view.h"
#include "lvgl.h"

namespace home_assistant {

struct HaPage {
  lv_obj_t* screen = nullptr;
  HaView::Mode mode = HaView::Mode::form;
  // The form.
  lv_obj_t* note = nullptr;  // at the top, plain: a log-out that could not erase the saved login (ErrorPlace::top)
  lv_obj_t* url = nullptr;  // the fields
  lv_obj_t* username = nullptr;
  lv_obj_t* password = nullptr;
  lv_obj_t* find = nullptr;
  lv_obj_t* url_line = nullptr;  // under URL: the search, or a URL error
  lv_obj_t* error = nullptr;     // under PASSWORD
  lv_obj_t* log_in = nullptr;    // its words: view.log_in_text
  // The two-factor step.
  lv_obj_t* code = nullptr;
  lv_obj_t* code_line = nullptr;
  lv_obj_t* pad = nullptr;
  lv_obj_t* verify = nullptr;
  // Logged in.
  lv_obj_t* status = nullptr;
  lv_obj_t* stats_note = nullptr;  // under STATUS, warn: the stats sensors refused (hidden when not)
};

struct HaPageCallbacks {
  std::function<void()> on_back;  // the form and logged in: back to SETTINGS; the two-factor step: back to the form
  std::function<void()> on_url;   // a field: its typing page
  std::function<void()> on_username;
  std::function<void()> on_password;
  std::function<void()> on_find;
  std::function<void()> on_log_in;
  std::function<void(char digit)> on_digit;  // the two-factor pad, in the key's own event
  std::function<void()> on_delete;
  std::function<void()> on_verify;
  std::function<void()> on_log_out;  // asks first (open_log_out_confirm)
};

HaPage open_ha_page(const HaView& view, const HaPageCallbacks& callbacks);
// In place, for a view of the page's own mode: nothing is built. May be called from a pad key's own tap.
void update_ha_page(const HaPage& page, const HaView& view);
// "Log out of Home Assistant?", what stops, CANCEL and LOG OUT over the logged-in page.
void open_log_out_confirm(const HaPage& page, std::function<void()> on_log_out);

}  // namespace home_assistant
