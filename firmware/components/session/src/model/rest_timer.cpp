#include "session/model/rest_timer.h"

#include <algorithm>

namespace session {
namespace {

constexpr int64_t kMaxOverS = 599;

}  // namespace

RestView get_rest(int64_t last_set_ms, int32_t rest_s, int32_t extra_s, int64_t now_ms) {
  const int64_t total_ms = (int64_t{rest_s} + extra_s) * 1000;
  const int64_t elapsed_ms = std::max<int64_t>(now_ms - last_set_ms, 0);  // the clock may have been set back
  if (elapsed_ms < total_ms) {
    return {.is_shown = true,
            .is_over = false,
            .seconds = static_cast<int32_t>((total_ms - elapsed_ms + 999) / 1000),
            .permille = static_cast<int32_t>(elapsed_ms * 1000 / total_ms)};
  }
  const int64_t over_s = (elapsed_ms - total_ms) / 1000;
  if (over_s > kMaxOverS) return {};
  return {.is_shown = true, .is_over = true, .seconds = static_cast<int32_t>(over_s), .permille = 1000};
}

}  // namespace session
