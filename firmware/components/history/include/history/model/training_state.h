#pragma once
// Everything the journal and the seeds say, typed.
#include <optional>
#include <vector>

#include "exercises/model/exercise.h"
#include "history/model/training_settings.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"
#include "session/model/equipment.h"
#include "session/model/session.h"

namespace history {

struct TrainingState {
  std::vector<exercises::Exercise> exercises;
  std::vector<routines::Routine> routines;
  routines::Rotation rotation;
  TrainingSettings settings;
  std::vector<session::WeightPlate> plates;
  std::vector<session::Handle> handles;
  std::vector<session::Session> sessions;
  std::vector<session::LoggedSet> sets;  // by logged_at_ms, then seq
  // Kept as records: the home_assistant and trigger slices decode them.
  std::optional<journal::Record> ha_settings;  // the newest `ha_settings` record
  std::vector<journal::Record> triggers;       // the newest version of every `trigger`, hidden ones too

  // nullptr when there is none; hidden ones are found too.
  const exercises::Exercise* find_exercise(const journal::RecordId& id) const;
  const routines::Routine* find_routine(const journal::RecordId& id) const;
  const session::Session* find_session(const journal::RecordId& id) const;
};

// GLOSSARY "Counted" (session/model/session_rules.h), and as the server's stats: the set's exercise has a record.
bool is_set_counted(const TrainingState& state, const session::LoggedSet& set);
bool is_session_counted(const TrainingState& state, const session::Session& session);
// Every counted session, sorted by id, in one pass over the sets.
std::vector<const session::Session*> find_counted_sessions(const TrainingState& state);

}  // namespace history
