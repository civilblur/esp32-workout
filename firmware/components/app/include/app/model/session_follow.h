#pragma once
// The open session screen follows what was done on another device (spec "Following what was done on another device"):
// its selection moves to the shown state's next exercise only when the shown last set is later (L2) than the last one
// this screen has seen and was not logged here; it takes the shown variant unless its own variant write is in flight.
// "Last seen" is seeded when the screen opens, without a move, so opening, an undo here or a restart moves nothing.
// Pure.
#include <cstdint>
#include <optional>
#include <utility>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "session/model/live_state.h"

namespace app {

class SessionFollow {
 public:
  void seed(const session::LiveState& shown);  // the screen opened: remembers the shown last set, moves nothing
  // The exercise to select now: the shown next exercise when the shown last set is later than the last seen and was
  // not logged here (pulled: no seq, or not in the store yet). Any later last set is seen from then on.
  std::optional<journal::RecordId> take_selection(const session::LiveState& shown, const history::TrainingState& state);

 private:
  std::optional<std::pair<int64_t, journal::RecordId>> last_seen_;
};

// The variant the open screen of `routine_id` takes from the shown state: its session's, unless an own variant write
// is in flight or the shown session is another routine's.
std::optional<int32_t> take_shown_variant(const session::LiveState& shown,
                                          const std::optional<journal::RecordId>& routine_id,
                                          bool is_variant_write_pending);

// The shown session when it is of `routine_id` (none matches none): the screen's running session, which ends at its
// ends_at_ms (L7: the shown state has none from then on).
const session::LiveState::Session* find_screen_session(const session::LiveState& shown,
                                                       const std::optional<journal::RecordId>& routine_id);

}  // namespace app
