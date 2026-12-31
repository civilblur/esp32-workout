#pragma once
// The session screen's +1 MIN (GLOSSARY "Rest change"): one new rest_change record for the rest on screen. The store
// takes one write at a time, so a tap during another write (a sync pull's) is kept and written when that write has
// ended: one minute, not a queue, so further taps during the same write add nothing. Main loop only. Pure:
// SessionController (src/ui/session_controller.cpp) holds one.
#include <cstdint>
#include <optional>

#include "history/service/training_store.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"

namespace app {

class RestMinute {
 public:
  explicit RestMinute(history::TrainingStore& training) : training_(training) {}

  // +1 MIN on the rest as shown: the rest after `set_id` (`session_id` is information). Written now, or kept while a
  // write is in flight.
  void tap(const journal::RecordId& session_id, const journal::RecordId& set_id, journal::RecordTime now,
           history::TrainingStore::Done on_done);
  // Writes the kept minute once the store is free. Dropped when the shown rest is not the set it was tapped on
  // (`shown_set_id`; none: no rest shown): another set runs another rest.
  void poll(const std::optional<journal::RecordId>& shown_set_id, journal::RecordTime now,
            history::TrainingStore::Done on_done);

 private:
  struct Kept {
    journal::RecordId session_id;
    journal::RecordId set_id;
  };
  void write(const Kept& rest, journal::RecordTime now, history::TrainingStore::Done on_done);

  history::TrainingStore& training_;
  std::optional<Kept> kept_;
};

}  // namespace app
