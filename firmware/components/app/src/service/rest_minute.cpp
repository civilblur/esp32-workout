#include "app/service/rest_minute.h"

#include <utility>

#include "session/model/rest_timer.h"

namespace app {

void RestMinute::tap(const journal::RecordId& session_id, const journal::RecordId& set_id, journal::RecordTime now,
                     history::TrainingStore::Done on_done) {
  const Kept rest{session_id, set_id};
  if (training_.is_writing()) {
    kept_ = rest;
    return;
  }
  write(rest, now, std::move(on_done));
}

void RestMinute::poll(const std::optional<journal::RecordId>& shown_set_id, journal::RecordTime now,
                      history::TrainingStore::Done on_done) {
  if (!kept_ || training_.is_writing()) return;
  const Kept rest = *kept_;
  kept_.reset();  // before the write: its answer may come at once and look again
  if (shown_set_id == rest.set_id) write(rest, now, std::move(on_done));
}

void RestMinute::write(const Kept& rest, journal::RecordTime now, history::TrainingStore::Done on_done) {
  training_.add_rest_change(rest.session_id, rest.set_id, session::kRestStepS * 1000, now, std::move(on_done));
}

}  // namespace app
