#pragma once

#include <cstdint>
#include <string>

namespace exercises {

// Grams as kilograms, without trailing zeros: 8250 → "8.25", 8000 → "8".
std::string to_kg_text(int32_t grams);

}  // namespace exercises
