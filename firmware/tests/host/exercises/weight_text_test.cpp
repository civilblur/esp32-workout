#include "exercises/model/weight_text.h"

#include <doctest/doctest.h>

#include <limits>

TEST_CASE("weight_text.kg") {
  CHECK(exercises::to_kg_text(8000) == "8");
  CHECK(exercises::to_kg_text(8250) == "8.25");
  CHECK(exercises::to_kg_text(52500) == "52.5");
  CHECK(exercises::to_kg_text(0) == "0");
  CHECK(exercises::to_kg_text(-500) == "-0.5");
  CHECK(exercises::to_kg_text(1) == "0.001");
  CHECK(exercises::to_kg_text(std::numeric_limits<int32_t>::min()) == "-2147483.648");
}
