#pragma once
// The session screen's +1 MIN (GLOSSARY "Rest end"): one new version of the session's record. The store takes one write
// at a time, so a tap during another write (a sync pull's) is kept and written when that write has ended: one minute,
// not a queue, so further taps during the same write add nothing. Main loop only. Pure: SessionController
// (src/ui/session_controller.cpp) holds one.
#include <cstdint>
#include <optional>

#include "history/service/training_store.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "session/model/session.h"

namespace app {

class RestMinute {
 public:
  explicit RestMinute(history::TrainingStore& training) : training_(training) {}

  // +1 MIN on the rest after `last`, the session's last counted set. Written now, or kept while a write is in flight.
  void tap(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
           history::TrainingStore::Done on_done);
  // Writes the kept minute once the store is free. Dropped when `last` is not the set it was tapped on: another set
  // runs another rest.
  void poll(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
            history::TrainingStore::Done on_done);

 private:
  void write(const session::LoggedSet& last, int32_t rest_s, journal::RecordTime now,
             history::TrainingStore::Done on_done);

  history::TrainingStore& training_;
  std::optional<journal::RecordId> kept_set_id_;
};

}  // namespace app
