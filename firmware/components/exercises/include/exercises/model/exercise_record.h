#pragma once

#include <string>

#include "exercises/model/exercise.h"
#include "journal/model/record.h"
#include "shared/model/error.h"

namespace exercises {

// The record's data (protocol/README.md "Kinds and data fields").
std::string encode_exercise_data(const Exercise& exercise);

// protocol_invalid for another kind, or a required field missing or wrong.
shared::Result<Exercise> decode_exercise(const journal::Record& record);

}  // namespace exercises
