#include "app/service/rest_minute.h"

#include <utility>

#include "session/model/rest_timer.h"

namespace app {

void RestMinute::tap(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
                     history::TrainingStore::Done on_done) {
  if (training_.is_writing()) {
    kept_set_id_ = last.id;
    return;
  }
  write(last, rest_s, now, std::move(on_done));
}

void RestMinute::poll(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
                      history::TrainingStore::Done on_done) {
  if (!kept_set_id_ || training_.is_writing()) return;
  const bool is_same_rest = *kept_set_id_ == last.id;
  kept_set_id_.reset();  // before the write: its answer may come at once and look again
  if (is_same_rest) write(last, rest_s, now, std::move(on_done));
}

void RestMinute::write(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
                       history::TrainingStore::Done on_done) {
  const session::Session* session = training_.get_state().find_session(last.session_id);
  if (session == nullptr) return on_done(std::unexpected(shared::Error::not_found));
  training_.set_session_rest(session->id, session::add_rest_step(session->rest, last, rest_s), now,
                             std::move(on_done));
}

}  // namespace app
