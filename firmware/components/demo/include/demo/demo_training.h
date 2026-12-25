#pragma once
// A made-up training history for the simulator and host tests, written to the journal and applied to the store (both
// loaded: history::load_training, the journal writable).
#include <cstdint>
#include <optional>

#include "history/service/training_store.h"
#include "journal/service/journal.h"

namespace demo {

// The sessions of the Home mockup's 16 weeks, the last week being now_ms's: rotating A1, B1, A2, B2, every set of each
// at 18:00. Dumbbell exercises start at 6 kg, barbell at 40 kg, bodyweight stays at 0; the others rise 0.5 kg every
// second session of the exercise. last_session_days_ago: the newest session on that day instead of the pattern's; the
// pattern's other sessions on or after that day are left out.
void fill_demo_history(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms,
                       std::optional<int32_t> last_session_days_ago = std::nullopt);

// About a year of the same, three sessions a week (149): STATS over ALL.
void fill_demo_year(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms);

// A running Routine B · B1 session: its first set_count sets, 2 min apart, the last minutes_ago before now_ms, each
// with the weight of the last time (else the start weight).
void start_demo_session(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms, int32_t minutes_ago,
                        int32_t set_count);

}  // namespace demo
