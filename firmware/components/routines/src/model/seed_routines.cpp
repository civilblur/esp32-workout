#include "routines/model/seed_routines.h"

#include "journal/model/seed_records.h"
#include "routines/model/routine_record.h"

namespace routines {

std::vector<Routine> make_seed_routines() {
  return journal::decode_seed_records(journal::RecordKind::routine, decode_routine);
}

Rotation make_seed_rotation() {
  auto rotations = journal::decode_seed_records(journal::RecordKind::rotation, decode_rotation);
  return rotations.empty() ? Rotation{} : std::move(rotations.front());
}

}  // namespace routines
