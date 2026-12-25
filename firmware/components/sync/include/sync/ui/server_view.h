#pragma once
// What Settings' Server page (GLOSSARY "Server page") and the pairing page show, as plain data: no LVGL.

#include <optional>
#include <string>
#include <string_view>

#include "sync/model/pairing_entry.h"
#include "sync/model/server_address.h"
#include "sync/model/sync_status.h"
#include "ui_kit/widget_specs.h"

namespace server_sync {

struct ServerView {
  std::string address_text;           // as typed (host:port), or "Not set"
  std::string status_text;            // the sync state's words
  std::optional<std::string> notice;  // under the list, in warn
  bool is_paired = false;             // UNPAIR, else PAIR
};

ServerView make_server_view(const SyncStatus& status, std::optional<ServerAddress> address,
                            std::string_view synced_clock_text);

struct PairingView {
  ui_kit::CodeBoxesSpec boxes;
  std::string message;  // one line under the boxes
  bool is_message_warn = false;
  bool shows_set_address = false;  // SET ADDRESS in the header
  bool is_pad_enabled = true;
};

PairingView make_pairing_view(const PairingEntry& entry);

}  // namespace server_sync
