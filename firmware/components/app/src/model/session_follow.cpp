#include "app/model/session_follow.h"

#include <algorithm>
#include <ranges>

namespace app {

void SessionFollow::seed(const session::LiveState& shown) {
  if (shown.session) last_seen_ = {shown.session->last_logged_at_ms, shown.session->last_set_id};
}

std::optional<journal::RecordId> SessionFollow::take_selection(const session::LiveState& shown,
                                                               const history::TrainingState& state) {
  if (!shown.session) return std::nullopt;
  const std::pair<int64_t, journal::RecordId> last{shown.session->last_logged_at_ms, shown.session->last_set_id};
  if (last_seen_ && last <= *last_seen_) return std::nullopt;
  last_seen_ = last;
  // Logged here: an own record has a seq; a pulled one has none.
  const auto here = std::ranges::find(std::views::reverse(state.sets), last.second, &session::LoggedSet::id);
  if (here != std::views::reverse(state.sets).end() && here->seq != 0) return std::nullopt;
  return shown.session->next_exercise_id;
}

std::optional<int32_t> take_shown_variant(const session::LiveState& shown,
                                          const std::optional<journal::RecordId>& routine_id,
                                          bool is_variant_write_pending) {
  const session::LiveState::Session* session = find_screen_session(shown, routine_id);
  if (session == nullptr || is_variant_write_pending || session->variant_index < 0) return std::nullopt;
  return session->variant_index;
}

const session::LiveState::Session* find_screen_session(const session::LiveState& shown,
                                                       const std::optional<journal::RecordId>& routine_id) {
  if (!shown.session || shown.session->routine_id != routine_id) return nullptr;
  return &*shown.session;
}

}  // namespace app
