#include "session/model/equipment.h"

#include "journal/model/seed_records.h"
#include "session/model/session_record.h"

namespace session {

std::vector<WeightChip> make_seed_chips() {
  return journal::decode_seed_records(journal::RecordKind::weight_chip, decode_weight_chip);
}

std::vector<Handle> make_seed_handles() {
  return journal::decode_seed_records(journal::RecordKind::handle, decode_handle);
}

}  // namespace session
