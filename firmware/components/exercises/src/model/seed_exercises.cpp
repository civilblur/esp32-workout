#include "exercises/model/seed_exercises.h"

#include "exercises/model/exercise_record.h"
#include "journal/model/seed_records.h"

namespace exercises {

std::vector<Exercise> make_seed_exercises() {
  return journal::decode_seed_records(journal::RecordKind::exercise, decode_exercise);
}

}  // namespace exercises
