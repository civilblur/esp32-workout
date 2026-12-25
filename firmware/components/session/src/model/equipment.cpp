#include "session/model/equipment.h"

#include "journal/model/seed_records.h"
#include "session/model/session_record.h"

namespace session {

std::vector<WeightPlate> make_seed_plates() {
  return journal::decode_seed_records(journal::RecordKind::weight_plate, decode_weight_plate);
}

std::vector<Handle> make_seed_handles() {
  return journal::decode_seed_records(journal::RecordKind::handle, decode_handle);
}

}  // namespace session
