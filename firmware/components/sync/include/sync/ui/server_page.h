#pragma once
// The Server page, the pairing page (Pairing.dc.html) and the server address page, built from their views
// (sync/ui/server_view.h). Each open_* builds a screen and loads it; its status bar is the screen's first child. A
// callback comes from inside the tapped object's own event: whatever it does to the page runs from a posted job.

#include <functional>
#include <string>

#include "lvgl.h"
#include "sync/ui/server_view.h"

namespace server_sync {

struct ServerPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* address = nullptr;  // the values of the two rows
  lv_obj_t* status = nullptr;
  lv_obj_t* notice = nullptr;
  lv_obj_t* pair = nullptr;  // one of the two buttons shows
  lv_obj_t* unpair = nullptr;
};

struct ServerPageCallbacks {
  std::function<void()> on_back;
  std::function<void()> on_address;
  std::function<void()> on_pair;
  std::function<void()> on_unpair;  // asks first (open_unpair_confirm)
};

ServerPage open_server_page(const ServerView& view, const ServerPageCallbacks& callbacks);
void update_server_page(const ServerPage& page, const ServerView& view);  // in place: nothing is built
void open_unpair_confirm(const ServerPage& page, std::function<void()> on_unpair);

struct PairingPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* set_address = nullptr;  // in the header
  lv_obj_t* boxes = nullptr;
  lv_obj_t* message = nullptr;
  lv_obj_t* pad = nullptr;
};

struct PairingPageCallbacks {
  std::function<void()> on_back;
  std::function<void()> on_set_address;
  std::function<void(char digit)> on_digit;
  std::function<void()> on_delete;
};

PairingPage open_pairing_page(const PairingView& view, const PairingPageCallbacks& callbacks);
// In place; may be called from a key's own tap.
void update_pairing_page(const PairingPage& page, const PairingView& view);

struct AddressPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* problem = nullptr;  // under the field, hidden until a save is refused
};

// text: the address the field starts with (empty: its hint shows). SAVE is ready for a text parse_server_address
// takes; on_save gets it as typed.
AddressPage open_address_page(const std::string& text, std::function<void()> on_back,
                              std::function<void(std::string typed)> on_save);
// The line under the field, until the next key.
void show_address_problem(const AddressPage& page, const std::string& words);

}  // namespace server_sync
