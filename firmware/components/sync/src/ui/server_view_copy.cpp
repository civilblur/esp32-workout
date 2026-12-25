// make_server_view, make_pairing_view: see sync/ui/server_view.h.
#include <array>

#include "copy/copy.h"
#include "sync/ui/server_view.h"
#include "sync/ui/sync_status_text.h"

namespace server_sync {
namespace {

using copy::CopyId;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

CopyId get_message_id(PairingStep step) {
  switch (step) {
    case PairingStep::typing: break;
    case PairingStep::pairing: return CopyId::pairing_busy;
    case PairingStep::wrong: return CopyId::pairing_wrong;
    case PairingStep::no_server: return CopyId::pairing_no_server;
    case PairingStep::failed: return CopyId::pairing_failed;
  }
  return CopyId::pairing_hint;
}

}  // namespace

ServerView make_server_view(const SyncStatus& status, std::optional<ServerAddress> address,
                            std::string_view synced_clock_text) {
  ServerView view;
  view.address_text = address ? to_shown_text(*address) : get_words(CopyId::not_set);
  view.status_text = make_server_value(status, synced_clock_text);
  view.is_paired = status.state != SyncState::not_paired;
  if (status.is_rejected) {
    view.notice = get_words(CopyId::pairing_ended);
  } else if (status.refused_record_count == 1) {
    view.notice = get_words(CopyId::records_refused_one);
  } else if (status.refused_record_count > 1) {
    const std::string count = std::to_string(status.refused_record_count);
    const std::array<std::string_view, 1> values{count};
    view.notice = copy::format_copy(CopyId::records_refused, copy::Language::en, values);
  }
  return view;
}

PairingView make_pairing_view(const PairingEntry& entry) {
  PairingView view;
  view.boxes = {.digits = entry.digits,
                .length = static_cast<int32_t>(kPairingCodeLength),
                .is_wrong = entry.step == PairingStep::wrong,
                .has_caret = entry.step == PairingStep::typing};
  view.message = get_words(get_message_id(entry.step));
  view.is_message_warn = entry.step != PairingStep::typing && entry.step != PairingStep::pairing;
  view.shows_set_address = entry.step == PairingStep::no_server;
  view.is_pad_enabled = entry.step != PairingStep::pairing;
  return view;
}

}  // namespace server_sync
