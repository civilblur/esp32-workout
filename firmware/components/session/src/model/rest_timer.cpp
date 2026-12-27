#include "session/model/rest_timer.h"

#include <algorithm>
#include <limits>

namespace session {
namespace {

constexpr int64_t kMaxOverS = 599;

}  // namespace

int64_t get_rest_end_ms(const std::optional<RestEnd>& rest, const LoggedSet& last, int32_t rest_s) {
  if (rest && rest->set_id == last.id) return rest->ends_at_ms;
  return last.logged_at_ms + int64_t{rest_s} * 1000;
}

RestEnd add_rest_step(const std::optional<RestEnd>& rest, const LoggedSet& last, int32_t rest_s) {
  return {last.id, get_rest_end_ms(rest, last, rest_s) + int64_t{kRestStepS} * 1000};
}

int32_t get_rest_total_s(int64_t ends_at_ms, const LoggedSet& last) {
  const int64_t total_s = (std::max<int64_t>(ends_at_ms - last.logged_at_ms, 0) + 999) / 1000;
  return static_cast<int32_t>(std::min<int64_t>(total_s, std::numeric_limits<int32_t>::max()));
}

RestView get_rest(int64_t ends_at_ms, int32_t total_s, int64_t now_ms) {
  const int64_t total_ms = int64_t{std::max<int32_t>(total_s, 0)} * 1000;
  // Never more left than the whole: the clock may have been set back.
  const int64_t left_ms = std::min(ends_at_ms - now_ms, total_ms);
  if (left_ms > 0) {
    return {.is_shown = true,
            .is_over = false,
            .seconds = static_cast<int32_t>((left_ms + 999) / 1000),
            .permille = static_cast<int32_t>((total_ms - left_ms) * 1000 / total_ms)};
  }
  const int64_t over_s = std::max<int64_t>(now_ms - ends_at_ms, 0) / 1000;
  if (over_s > kMaxOverS) return {};
  return {.is_shown = true, .is_over = true, .seconds = static_cast<int32_t>(over_s), .permille = 1000};
}

}  // namespace session
