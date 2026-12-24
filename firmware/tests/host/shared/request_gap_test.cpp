#include <doctest/doctest.h>

#include "shared/model/request_gap.h"

TEST_CASE("requests to one host go at least 2 s apart") {
  CHECK(shared::get_request_gap_wait_ms(std::nullopt, 5'000) == 0);  // the first request goes at once
  CHECK(shared::get_request_gap_wait_ms(5'000, 5'300) == 1'700);     // 0.3 s after: waits the rest of the 2 s
  CHECK(shared::get_request_gap_wait_ms(5'000, 6'000) == 1'000);  // 1.0 s apart still got 429 on the board (Task 13)
  CHECK(shared::get_request_gap_wait_ms(5'000, 7'000) == 0);
  CHECK(shared::get_request_gap_wait_ms(5'000, 65'000) == 0);  // the 60 s refresh never waits
  CHECK(shared::get_request_gap_wait_ms(5'000, 4'000) == 2'000);  // a clock that went back waits one gap at most
}

TEST_CASE("SL's hosts share one gap: a request to one waits for the others' (board 2026-12-13)") {
  // A departures ask 52 ms after a Deviations ask got 429 (the gap was per host).
  CHECK(shared::get_request_gap_key("https://transport.integration.sl.se") == "integration.sl.se");
  CHECK(shared::get_request_gap_key("https://deviations.integration.sl.se") == "integration.sl.se");
  CHECK(shared::get_request_gap_key("https://journeyplanner.integration.sl.se") == "integration.sl.se");
  CHECK(shared::get_request_gap_key("https://realtime-api.trafiklab.se") == "trafiklab.se");
  CHECK(shared::get_request_gap_key("https://example.se") == "example.se");  // two labels: the host itself
  CHECK(shared::get_request_gap_key("http://192.168.8.1:80") == "192.168.8.1:80");  // an address: the host itself
}
