#include "doctest/doctest.h"
#include "shared/model/backoff.h"

TEST_CASE("backoff doubles from 1 s and stops at 30 s") {
  CHECK(shared::get_backoff_delay_ms(0) == 1000);
  CHECK(shared::get_backoff_delay_ms(4) == 16000);
  CHECK(shared::get_backoff_delay_ms(5) == 30000);
  CHECK(shared::get_backoff_delay_ms(40) == 30000);
}
