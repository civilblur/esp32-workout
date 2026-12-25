// press_digit, press_delete: see sync/model/pairing_entry.h.
#include "sync/model/pairing_entry.h"

namespace server_sync {

PairingEntry press_digit(PairingEntry entry, char digit) {
  if (entry.step == PairingStep::pairing) return entry;
  if (entry.step != PairingStep::typing) entry = {};
  if (entry.digits.size() < kPairingCodeLength) entry.digits += digit;
  return entry;
}

PairingEntry press_delete(PairingEntry entry) {
  if (entry.step == PairingStep::pairing) return entry;
  if (entry.step == PairingStep::wrong) return {};
  if (!entry.digits.empty()) entry.digits.pop_back();
  entry.step = PairingStep::typing;
  return entry;
}

bool is_ready_to_pair(const PairingEntry& entry) {
  return entry.step == PairingStep::typing && entry.digits.size() == kPairingCodeLength;
}

}  // namespace server_sync
