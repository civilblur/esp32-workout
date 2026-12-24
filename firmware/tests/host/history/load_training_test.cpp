#include "history/service/load_training.h"

#include <doctest/doctest.h>

#include <optional>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "journal/service/inline_journal_writer.h"
#include "routines/model/seed_routines.h"

namespace {

journal::WriterId make_writer() { return journal::RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value(); }

// A journal with one logged set.
void write_one_set(demo::MemoryJournalFiles& files) {
  journal::Journal journal{files, false};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
  REQUIRE(history::load_training(journal, store, make_writer));
  const auto& routine = store.get_state().routines.front();
  std::optional<bool> is_saved;
  store.log_set({.routine_id = routine.id, .variant_index = 0, .exercise_id = routine.entries.front().exercise_id,
                 .weight_g = 8000, .reps = 10},
                {journal::kBuildFloorUnixMs, false}, [&](auto result) { is_saved = result.has_value(); });
  scheduler.run_due();
  REQUIRE(is_saved == true);
}

}  // namespace

TEST_CASE("load_training: the seeds and the journal's records are the state") {
  demo::MemoryJournalFiles files;
  write_one_set(files);
  journal::Journal journal{files, false};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
  int32_t record_count = -1;
  REQUIRE(history::load_training(journal, store, make_writer, &record_count));

  CHECK(record_count == 2);  // the session and the set; seeds are not journal records
  CHECK(store.get_state().routines.size() == routines::make_seed_routines().size());
  CHECK(store.get_state().sessions.size() == 1);
  REQUIRE(store.get_state().sets.size() == 1);
  CHECK(store.get_state().sets.front().weight_g == 8000);
}

TEST_CASE("load_training: a read-only journal still loads") {
  demo::MemoryJournalFiles files;
  write_one_set(files);
  journal::Journal journal{files, true};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
  REQUIRE(history::load_training(journal, store, make_writer));

  CHECK(journal.get_status().state == journal::JournalState::read_only);
  CHECK(store.get_state().sets.size() == 1);
}

TEST_CASE("load_training: an unreadable journal leaves the seeds") {
  demo::MemoryJournalFiles files;
  write_one_set(files);
  files.set_unreadable(true);
  journal::Journal journal{files, false};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};

  CHECK_FALSE(history::load_training(journal, store, make_writer));
  CHECK(journal.get_status().state == journal::JournalState::unavailable);
  CHECK_FALSE(store.get_state().routines.empty());
  CHECK(store.get_state().sets.empty());
}
