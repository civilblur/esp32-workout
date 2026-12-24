#pragma once
// The HTTP worker's gap between two requests to one host (Task 23 on the board: SL Transport answered 429 to the
// second of two requests 0.3 s apart, and to the next request after such a pair; never to a single request). Task 13 on
// the board (2026-12-13): 1.0 s apart still got 429 on 2 of 5 pairs, so 2 s. SL's hosts share one gap (a departures ask
// 52 ms after a Deviations ask got 429, sl-429 report 2026-12-13).
#include <cstdint>
#include <optional>
#include <string_view>

namespace shared {

inline constexpr int64_t kRequestGapMs = 2'000;

// How long to wait before the next request to a host whose last request ended at last_ended_ms (nullopt: none yet):
// 0 once kRequestGapMs have passed.
int64_t get_request_gap_wait_ms(std::optional<int64_t> last_ended_ms, int64_t now_ms);

// The hosts that share one gap: an origin's host less its first label when it has three or more
// ("https://transport.integration.sl.se" → "integration.sl.se"), else the host (with its port); an address is itself.
std::string_view get_request_gap_key(std::string_view origin);

}  // namespace shared
