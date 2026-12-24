#pragma once

#include <vector>

#include "routines/model/routine.h"

namespace routines {

std::vector<Routine> make_seed_routines();  // protocol/seed.json's Routine A and B
Rotation make_seed_rotation();

}  // namespace routines
