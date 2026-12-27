// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/http_date.h at a4cb6b61; changed: nothing
#pragma once

#include <cstdint>
#include <string_view>

#include "shared/model/error.h"

namespace home_assistant {

// An HTTP Date header (IMF-fixdate, e.g. "Sun, 16 Nov 2026 14:05:09 GMT") → Unix seconds; protocol_invalid when it
// isn't one. Home Assistant's replies carry it: the board's first source of time (owner: "Use Home Assistant's time
// whenever possible").
shared::Result<int64_t> parse_http_date(std::string_view date_header);

// Home Assistant's time now, in Unix milliseconds: the Date header's second (the server's clock somewhere in that
// second: + 500 ms), plus half the round trip to the headers, plus the time since the headers arrived.
int64_t to_server_now_ms(int64_t date_unix_s, int64_t round_trip_ms, int64_t since_headers_ms);

}  // namespace home_assistant
