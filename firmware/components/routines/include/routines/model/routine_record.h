#pragma once

#include <string>

#include "journal/model/record.h"
#include "routines/model/routine.h"
#include "shared/model/error.h"

namespace routines {

// The records' data (protocol/README.md). `items` is the entries with {"variant_block":true} at the block's place.
std::string encode_routine_data(const Routine& routine);
shared::Result<Routine> decode_routine(const journal::Record& record);

std::string encode_rotation_data(const Rotation& rotation);
shared::Result<Rotation> decode_rotation(const journal::Record& record);

}  // namespace routines
