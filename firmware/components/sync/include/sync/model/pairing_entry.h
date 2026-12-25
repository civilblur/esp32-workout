#pragma once
// The pairing code as it is typed on the number pad (GLOSSARY "Number pad"), and where its pairing stands. Pure. The
// digits are a secret: never logged, never kept past the page.

#include <cstddef>
#include <string>

namespace server_sync {

inline constexpr size_t kPairingCodeLength = 6;

enum class PairingStep { typing, pairing, wrong, no_server, failed };

struct PairingEntry {
  std::string digits;
  PairingStep step = PairingStep::typing;
};

// Ignored while pairing or with all digits typed; after a failure the code starts again from this digit.
PairingEntry press_digit(PairingEntry entry, char digit);
// Ignored while pairing; a wrong code is cleared whole, else the last digit goes (and the code is typed again).
PairingEntry press_delete(PairingEntry entry);
// All digits typed and not sent yet.
bool is_ready_to_pair(const PairingEntry& entry);

}  // namespace server_sync
