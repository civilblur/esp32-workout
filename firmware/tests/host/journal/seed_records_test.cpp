#include "journal/model/seed_records.h"

#include <doctest/doctest.h>

#include <map>
#include <set>
#include <string>

#include "record_test_support.h"
#include "shared/model/json.h"

using journal::RecordKind;

TEST_CASE("seed_records.every_seed_decodes") {
  const auto records = journal::get_seed_records();
  REQUIRE(records.size() == 23);
  std::map<RecordKind, int> counts;
  std::set<std::string> ids;
  for (const auto& record : records) {
    ++counts[record.kind];
    ids.insert(record.id.to_hex());
    CHECK(record.writer == journal::WriterId{});
    // The seed revision (protocol/README.md "Seed data"): the exercises' second version brought their how-to.
    CHECK(record.changed_at_ms == (record.kind == RecordKind::exercise ? 1 : 0));
    CHECK(record.seq == 0);
    CHECK_FALSE(record.is_approx);
    CHECK_FALSE(record.is_hidden);
  }
  CHECK(ids.size() == records.size());
  CHECK(counts == std::map<RecordKind, int>{{RecordKind::exercise, 15},
                                            {RecordKind::routine, 2},
                                            {RecordKind::rotation, 1},
                                            {RecordKind::settings, 1},
                                            {RecordKind::handle, 1},
                                            {RecordKind::weight_plate, 2},
                                            {RecordKind::ha_settings, 1}});
  for (const char* id : {"3dc2b587efdd71d81810a42c910d4fd0",    // exercise/front-squats
                         "1a09f4c29bea4781fd72169b600ea0cd",    // routine/routine-a
                         "6d2f1c399b65dab6321179a97a869753",    // routine/routine-b
                         "74d6a05d3fc075f17322ad6a1afd22e9",    // rotation/main
                         "e4e53ab7f7349569bc7546f9eccb9f85",    // settings/main
                         "9b136563f5e411d4799922166284d2b5"}) {  // ha_settings/main
    CHECK(ids.contains(id));
  }
}

// The generated file is protocol/seed.json, record for record: a changed seed.json without a new .inc fails here.
TEST_CASE("seed_records.match_seed_json") {
  const auto json = shared::parse_json(test_support::read_protocol_file("seed.json"));
  REQUIRE(json.has_value());
  const cJSON* items = shared::get_json_array(json->get(), "records");
  REQUIRE(items != nullptr);
  const auto records = journal::get_seed_records();
  REQUIRE(static_cast<size_t>(cJSON_GetArraySize(items)) == records.size());
  size_t index = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, items) {
    const auto expected = journal::decode_record_json(shared::to_json_text(*item));
    REQUIRE(expected.has_value());
    CHECK(records[index].id == expected->id);
    CHECK(records[index].kind == expected->kind);
    CHECK(records[index].data == expected->data);
    ++index;
  }
}
