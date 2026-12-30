#pragma once
// GLOSSARY "Rest timer" and "Rest end": counted from the last set's record time, so it survives a restart; `+1 MIN`
// moves the end, which the session record carries to the web app and back.
#include <cstdint>
#include <optional>
#include <span>

#include "session/model/session.h"

namespace session {

inline constexpr int32_t kRestStepS = 60;  // what +1 MIN adds

struct RestView {
  bool is_shown = false;
  bool is_over = false;
  int32_t seconds = 0;   // left; when over, past the end
  int32_t permille = 0;  // elapsed; 1000 when over
};

// The records rules' ranges (protocol/README.md): a rest of 0-600 s, a rest change of 1000-600000 ms. A pushed record is
// never content-checked, so the end reads its numbers within them, as the server and the web app do.
inline constexpr int32_t kMaxRestS = 600;
inline constexpr int32_t kMinAddMs = 1'000;
inline constexpr int32_t kMaxAddMs = 600'000;

// L3 (GLOSSARY "Rest end"): when the rest after `last`, the newest counted set, ends: its time, plus its exercise's
// rest, plus every shown rest change for it (`changes`: its set's, newest versions); the legacy `rest` of `last`'s own
// session counts only above that and only while it names `last`.
int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, std::span<const RestChange> changes,
                        const LoggedSet& last, int32_t rest_s);

// SL5: how long to wait for the next redraw of a readout counting to `ends_at_ms`: 15 ms after the readout's next
// turn of the second, as the web app's redraw.
uint32_t get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms);

// The whole rest's length, from the set to its end, a started second counted: 0 or more.
int32_t get_rest_total_s(int64_t ends_at_ms, const LoggedSet& last);

// A rest of `total_s` that ends at `ends_at_ms`. Shown until the readout would pass 9:59 over.
RestView get_rest(int64_t ends_at_ms, int32_t total_s, int64_t now_ms);

}  // namespace session
