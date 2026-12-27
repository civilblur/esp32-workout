// Copied from esp32-music-display components/shared/src/service/outgoing_gate.cpp at a4cb6b61; changed: a class (no process-wide reader), logs through its `log` member
#include "shared/service/outgoing_gate.h"

namespace shared {

void OutgoingGate::log_refused(std::string text) {
  if (text == last_refused_text_) return;
  if (log) log(text);
  last_refused_text_ = std::move(text);
}

bool OutgoingGate::is_outgoing_allowed(std::string_view address, uint16_t default_port) {
  const Result<OutgoingDestination> destination = make_outgoing_destination(address, default_port);
  if (!destination) {
    log_refused("outgoing refused: an address it can't read");
    return false;
  }
  const OutgoingAllowlist allowlist = read_allowlist_ ? read_allowlist_() : OutgoingAllowlist{};
  if (is_destination_allowed(allowlist, *destination)) return true;
  log_refused(to_outgoing_refused_text(*destination));
  return false;
}

}  // namespace shared
