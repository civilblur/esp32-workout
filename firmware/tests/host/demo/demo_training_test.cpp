#include "demo/demo_training.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "history/model/home_summary.h"
#include "history/model/training_days.h"
#include "history/service/load_training.h"
#include "journal/service/inline_journal_writer.h"
#include "local_time/model/stockholm_time.h"

namespace {

constexpr calendar::Date kToday{2026, 12, 24};

int64_t make_ms(const calendar::Date& date, int32_t hour, int32_t minute) {
  return local_time::from_stockholm(date, hour * 60 + minute, 0, 0) * 1000;
}
const int64_t kNow = make_ms(kToday, 9, 41);

struct Device {
  demo::MemoryJournalFiles files;
  journal::Journal journal{files, false};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};

  Device() {
    REQUIRE(history::load_training(journal, store, [] {
      return journal::RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value();
    }));
  }
  const history::TrainingState& state() const { return store.get_state(); }
  std::string tag(const session::Session& session) const {
    const auto* routine = state().find_routine(*session.routine_id);
    return routines::get_variant_tag(*routine, session.variant_index);
  }
  // The weight of the exercise's first set in each session that has it, oldest first.
  std::vector<int32_t> weights(const std::string& name) const {
    std::vector<int32_t> found;
    for (const session::LoggedSet& set : state().sets) {
      if (set.set_number == 1 && state().find_exercise(set.exercise_id)->name == name) found.push_back(set.weight_g);
    }
    return found;
  }
};

}  // namespace

TEST_CASE("demo_training: 16 weeks of the Home mockup's pattern") {
  Device device;
  demo::fill_demo_history(device.journal, device.store, kNow);

  const auto days = history::get_training_days(device.state());
  REQUIRE(days.size() == 29);
  CHECK(days.front() == calendar::to_day_number({2026, 9, 7}));  // Monday, 15 weeks before this one
  CHECK(days.back() == calendar::to_day_number({2026, 12, 21}));
  CHECK(device.state().sessions.size() == 29);

  auto sessions = device.state().sessions;
  std::ranges::sort(sessions, {}, &session::Session::started_at_ms);
  const std::vector<std::string> rotation{"A1", "B1", "A2", "B2"};
  for (size_t i = 0; i < sessions.size(); ++i) {
    CHECK(device.tag(sessions[i]) == rotation[i % 4]);
    CHECK_FALSE(sessions[i].is_hidden);
    CHECK(sessions[i].started_at_ms == make_ms(sessions[i].day, 18, 0));
  }
  CHECK(std::ranges::none_of(device.state().sets, &session::LoggedSet::is_hidden));

  // Every set of the routine's sets x reps.
  int32_t expected = 0;
  for (const session::Session& session : sessions) {
    const auto* routine = device.state().find_routine(*session.routine_id);
    for (const auto& item : routines::get_session_items(*routine, session.variant_index)) expected += item.entry.sets;
  }
  CHECK(static_cast<int32_t>(device.state().sets.size()) == expected);
}

TEST_CASE("demo_training: the weights rise half a kilo every second session of the exercise") {
  Device device;
  demo::fill_demo_history(device.journal, device.store, kNow);

  const auto press = device.weights("Shoulder press");  // dumbbell, in every B session
  REQUIRE(press.size() == 14);
  CHECK(press[0] == 6000);
  CHECK(press[1] == 6000);
  CHECK(press[2] == 6500);
  CHECK(press.back() == 9000);
  CHECK(device.weights("Deadlifts").front() == 40000);  // barbell
  CHECK(device.weights("Sit-ups").back() == 0);         // bodyweight
}

TEST_CASE("demo_training: the newest session can be moved to some days ago") {
  Device device;
  demo::fill_demo_history(device.journal, device.store, kNow, 2);
  CHECK(history::make_home_summary(device.state(), {kNow, false}).days_since_last == 2);
  CHECK(history::get_training_days(device.state()).size() == 29);
}

// 12 days ago is before the pattern's last sessions: those give way, so the moved one stays the newest.
TEST_CASE("demo_training: a session moved far back keeps the sessions in time order") {
  Device device;
  demo::fill_demo_history(device.journal, device.store, kNow, 12);

  CHECK(history::make_home_summary(device.state(), {kNow, false}).days_since_last == 12);
  CHECK(history::get_training_days(device.state()).back() == calendar::to_day_number({2026, 12, 12}));
  // In the order they were written: each session after the one before it.
  CHECK(std::ranges::is_sorted(device.state().sessions, std::ranges::less_equal{}, &session::Session::started_at_ms));
}

TEST_CASE("demo_training: a running Routine B1 session, its last set some minutes ago") {
  Device device;
  demo::fill_demo_history(device.journal, device.store, kNow);
  demo::start_demo_session(device.journal, device.store, kNow, 12, 4);

  const auto running = history::make_home_summary(device.state(), {kNow, false}).running;
  REQUIRE(running);
  CHECK(running->set_count == 4);
  CHECK(running->minutes_since_last_set == 12);
  CHECK(running->variant_index == 0);
  CHECK(device.state().find_routine(*running->routine_id)->name == "Routine B");
  CHECK(device.weights("Shoulder press").back() == 9000);  // as last time
}

TEST_CASE("demo_training: a running session without a history starts at the start weights") {
  Device device;
  demo::start_demo_session(device.journal, device.store, kNow, 0, 4);
  CHECK(device.state().sets.size() == 4);
  CHECK(device.weights("Deadlifts").front() == 40000);
  CHECK(device.weights("Shoulder press").front() == 6000);
}
