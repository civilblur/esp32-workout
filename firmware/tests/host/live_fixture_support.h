#pragma once
// The shared live state fixture (protocol/fixtures/live-state.json) on the board: its records in a TrainingStore.
#include <doctest/doctest.h>

#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "history/service/training_store.h"
#include "journal/model/record_line.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "shared/model/json.h"

namespace live_fixture {

inline constexpr int64_t kT0 = 1797872520000;

inline const cJSON* get_fixture() {
  static const shared::Json json = [] {
    std::ifstream file{PROTOCOL_DIR "/fixtures/live-state.json"};
    REQUIRE(file.good());
    std::ostringstream text;
    text << file.rdbuf();
    auto parsed = shared::parse_json(text.str());
    REQUIRE(parsed.has_value());
    return std::move(*parsed);
  }();
  return json.get();
}

inline const cJSON* get(const cJSON* object, const char* key) { return cJSON_GetObjectItemCaseSensitive(object, key); }
inline std::string get_text(const cJSON* object, const char* key) {
  return shared::get_json_string(object, key).value_or("");
}
inline int64_t get_ms(const cJSON* object, const char* key) {
  return static_cast<int64_t>(shared::get_json_number(object, key).value_or(0));
}
inline bool is_null(const cJSON* object, const char* key) { return cJSON_IsNull(get(object, key)); }

inline journal::RecordId make_record_id(const std::string& hex) {
  const auto id = journal::RecordId::parse_hex(hex);
  REQUIRE(id.has_value());
  return *id;
}

// A fixture record ({id, kind, changed_at_ms, hidden, data}) as a pulled record from another writer.
inline journal::Record make_record(const cJSON* object) {
  shared::Json envelope{cJSON_Duplicate(object, true)};
  cJSON_AddStringToObject(envelope.get(), "writer", "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1");
  cJSON_AddBoolToObject(envelope.get(), "approx", false);
  if (get(envelope.get(), "hidden") == nullptr) cJSON_AddBoolToObject(envelope.get(), "hidden", false);
  auto record = journal::decode_record_json(shared::to_json_text(*envelope));
  REQUIRE(record.has_value());
  return *record;
}

inline journal::Record make_record(const std::string& json) {
  auto parsed = shared::parse_json(json);
  REQUIRE(parsed.has_value());
  return make_record(parsed->get());
}

// A store with the fixture's base records and a session gap; the case's own records go in with apply().
struct World {
  explicit World(int64_t gap_min = 120) : journal(files, false), writer(journal, scheduler) {
    REQUIRE(journal.open([] { return make_record_id("d2d2d2d2d2d2d2d2d2d2d2d2d2d2d2d2"); }, [](const auto&) {})
                .has_value());
    const cJSON* base = get(get_fixture(), "base_records");
    const cJSON* record = nullptr;
    cJSON_ArrayForEach(record, base) store.apply(make_record(record));
    store.apply(make_record(R"({"id":"f0000000000000000000000000000001","kind":"settings","changed_at_ms":1,)"
                            R"("data":{"weekly_target":2,"session_gap_min":)" +
                            std::to_string(gap_min) + "}}"));
  }
  void apply(const cJSON* records) {
    const cJSON* record = nullptr;
    cJSON_ArrayForEach(record, records) store.apply(make_record(record));
  }
  const history::TrainingState& finish() {
    store.finish_load();
    return store.get_state();
  }

  demo::MemoryJournalFiles files;
  FakeScheduler scheduler;
  journal::Journal journal;
  journal::InlineJournalWriter writer;
  history::TrainingStore store{writer};
};

// The fixture's ids: a prefix, zeros, the number in hex (32 characters).
inline std::string hex(const std::string& prefix, unsigned number) {
  char tail[17];
  std::snprintf(tail, sizeof tail, "%x", number);
  const std::string digits = tail;
  return prefix + std::string(32 - prefix.size() - digits.size(), '0') + digits;
}

}  // namespace live_fixture
