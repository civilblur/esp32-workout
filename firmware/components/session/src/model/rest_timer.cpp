#include "session/model/rest_timer.h"

#include <algorithm>
#include <limits>

namespace session {
namespace {

constexpr int64_t kMaxOverS = 599;

}  // namespace

int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, std::span<const RestChange> changes,
                        const LoggedSet& last, int32_t rest_s) {
  // Every term is bounded (a set time within +-2^53 ms, a rest to 600 s, changes to 600 s each): no overflow for any
  // count a journal can hold.
  int64_t end = last.logged_at_ms + int64_t{std::clamp<int32_t>(rest_s, 0, kMaxRestS)} * 1000;
  for (const RestChange& change : changes) {
    if (change.is_hidden || change.set_id != last.id) continue;
    end += std::clamp(change.add_ms, kMinAddMs, kMaxAddMs);
  }
  if (legacy && legacy->set_id == last.id) end = std::max(end, legacy->ends_at_ms);
  return end;
}

uint32_t get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms) {
  constexpr int64_t kAfterTurnMs = 15;
  const int64_t into_second = ((ends_at_ms - now_ms) % 1000 + 1000) % 1000;
  return static_cast<uint32_t>((into_second == 0 ? 1000 : into_second) + kAfterTurnMs);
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
