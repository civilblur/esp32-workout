#include "app/model/record_time_source.h"

#include <doctest/doctest.h>

#include "demo/memory_journal_files.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_scheduler.h"
#include "fakes/fake_system_time.h"
#include "fakes/memory_kv_store.h"
#include "journal/service/inline_journal_writer.h"
#include "local_time/model/stockholm_time.h"

TEST_CASE("record_time_floor: the later of the newest change and the last date's midnight") {
  const int64_t midnight = local_time::from_stockholm({2027, 1, 2}, 0, 0, 0) * 1000;
  CHECK(app::make_record_time_floor(5, std::nullopt) == 5);
  CHECK(app::make_record_time_floor(5, calendar::Date{2027, 1, 2}) == midnight);
  CHECK(app::make_record_time_floor(midnight + 1, calendar::Date{2027, 1, 2}) == midnight + 1);
}

TEST_CASE("record_time_source: the floor is taken at the first call, after the clock loaded the last date") {
  demo::MemoryJournalFiles files;
  journal::Journal journal{files, false};
  REQUIRE(journal.open([] { return journal::RecordId{}; }, [](const journal::Record&) {}));
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  FakeClock clock;  // never set
  FakeSystemTime system_time;
  MemoryKvStore store;
  REQUIRE(store.write_string("last_date", "20270102"));
  local_time::ClockService clock_service{clock, scheduler, store, system_time};

  const auto record_time = app::make_record_time_source(clock_service, clock, writer);
  const auto copy = record_time;
  clock_service.start();
  clock.uptime_ms = 1000;
  const int64_t midnight = local_time::from_stockholm({2027, 1, 2}, 0, 0, 0) * 1000;
  CHECK(record_time().unix_ms == midnight + 1000);
  CHECK(record_time().is_approximate);

  // A later record does not move the floor, in a copy either.
  journal::Record record;
  record.id.bytes[0] = 1;
  record.kind = journal::RecordKind::settings;
  record.changed_at_ms = midnight + 10'000;
  record.data = "{}";
  bool is_saved = false;
  writer.append({record}, journal::AppendKind::edit, [&](auto result) { is_saved = result.has_value(); });
  scheduler.run_due();
  REQUIRE(is_saved);
  clock.uptime_ms = 2000;
  CHECK(copy().unix_ms == midnight + 2000);
}

TEST_CASE("record_time_source: a known clock that reads ms stamps to the ms; a seconds-only one at its second") {
  demo::MemoryJournalFiles files;
  journal::Journal journal{files, false};
  REQUIRE(journal.open([] { return journal::RecordId{}; }, [](const journal::Record&) {}));
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  FakeClock clock;
  clock.unix_s = 1'800'000'000;
  FakeSystemTime system_time;
  MemoryKvStore store;
  local_time::ClockService clock_service{clock, scheduler, store, system_time};
  clock_service.start();  // a system clock already set counts as known
  REQUIRE(clock_service.is_known());
  const auto record_time = app::make_record_time_source(clock_service, clock, writer);
  CHECK(record_time().unix_ms == 1'800'000'000'000);  // whole seconds only: the start of the second
  clock.exact_unix_ms = 1'800'000'000'437;
  CHECK(record_time().unix_ms == 1'800'000'000'437);
  CHECK_FALSE(record_time().is_approximate);
}
