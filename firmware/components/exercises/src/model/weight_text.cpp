#include "exercises/model/weight_text.h"

#include <cstdlib>

namespace exercises {

std::string to_kg_text(int32_t grams) {
  const int64_t size = std::llabs(int64_t{grams});  // int64: INT32_MIN has no int32 opposite
  std::string text = (grams < 0 ? "-" : "") + std::to_string(size / 1000);
  if (size % 1000 != 0) {
    std::string decimals = std::to_string(1000 + size % 1000).substr(1);  // three digits, zeros in front
    decimals.erase(decimals.find_last_not_of('0') + 1);
    text += '.' + decimals;
  }
  return text;
}

}  // namespace exercises
