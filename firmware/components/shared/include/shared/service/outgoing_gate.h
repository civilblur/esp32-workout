// Copied from esp32-music-display components/shared/include/shared/service/outgoing_gate.h at a4cb6b61; changed: a class each guarded service holds (no process-wide reader), logs through its `log` member
#pragma once

// The one check before every outgoing request of the service that holds it (HaService: each login, token and REST
// request), asked when the request is sent, before anything connects; a destination the owner didn't set is refused
// there and logged. The allowlist is read anew for every check (the reader: what the service holds now), so a changed
// address replaces the old one at once. It guards against outside data steering a request elsewhere (an
// `entity_picture` on another host, a redirect target); it is no defence against code already running on the board.
// Main loop only.

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "shared/model/outgoing_allowlist.h"

namespace shared {

class OutgoingGate {
 public:
  // No reader: every destination is refused.
  explicit OutgoingGate(std::function<OutgoingAllowlist()> read_allowlist = {})
      : read_allowlist_(std::move(read_allowlist)) {}

  // `address` (a URL, or `host[:port]` with default_port when it has none; make_outgoing_destination) is allowed when
  // its host and port are on the allowlist. Otherwise false, and the refusal is logged once in a row
  // (to_outgoing_refused_text: host and port only, never a path, a query or a token; an address it can't read as
  // `outgoing refused: an address it can't read`).
  bool is_outgoing_allowed(std::string_view address, uint16_t default_port = 0);

  std::function<void(std::string_view)> log;

 private:
  void log_refused(std::string text);

  std::function<OutgoingAllowlist()> read_allowlist_;
  std::string last_refused_text_;  // logged once in a row
};

}  // namespace shared
