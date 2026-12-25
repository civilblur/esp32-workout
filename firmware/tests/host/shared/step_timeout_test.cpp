#include "shared/model/step_timeout.h"

#include <doctest/doctest.h>

TEST_CASE("get_step_timeout_ms is the time left, at most one step, 0 once the deadline has passed") {
  CHECK(shared::get_step_timeout_ms(0, 20'000, 10'000) == 10'000);
  CHECK(shared::get_step_timeout_ms(15'000, 20'000, 10'000) == 5'000);
  CHECK(shared::get_step_timeout_ms(19'999, 20'000, 10'000) == 1);
  CHECK(shared::get_step_timeout_ms(20'000, 20'000, 10'000) == 0);
  CHECK(shared::get_step_timeout_ms(90'000, 20'000, 10'000) == 0);
}
