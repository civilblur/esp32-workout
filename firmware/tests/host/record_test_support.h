#pragma once
// What the codec tests share: the seed records and protocol/fixtures/records of one kind.
#include <doctest/doctest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cJSON.h"
#include "journal/model/record_line.h"
#include "journal/model/seed_records.h"

namespace test_support {

inline std::string read_protocol_file(const std::string& name) {
  std::ifstream file(std::string(PROTOCOL_DIR) + "/" + name);
  REQUIRE(file.good());
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

inline journal::Record read_fixture(const std::string& kind_name) {
  const auto record = journal::decode_record_json(read_protocol_file("fixtures/records/" + kind_name + ".json"));
  REQUIRE(record.has_value());
  return *record;
}

// The fixture of the kind and every seed of the kind.
inline std::vector<journal::Record> read_samples(journal::RecordKind kind) {
  std::vector<journal::Record> samples{read_fixture(std::string(journal::to_kind_name(kind)))};
  for (const journal::Record& record : journal::get_seed_records()) {
    if (record.kind == kind) samples.push_back(record);
  }
  return samples;
}

// The record with one data key no codec knows.
inline journal::Record with_extra_key(journal::Record record) {
  REQUIRE(record.data.size() >= 2);
  record.data.insert(record.data.size() - 1, record.data == "{}" ? "\"x_extra\":1" : ",\"x_extra\":1");
  return record;
}

// decode → encode → decode gives an equal value, and a key the codec doesn't know is written back.
template <class Decode, class Encode>
void check_round_trip(journal::RecordKind kind, Decode decode, Encode encode) {
  for (const journal::Record& sample : read_samples(kind)) {
    CAPTURE(sample.data);
    const auto first = decode(with_extra_key(sample));
    REQUIRE(first.has_value());
    journal::Record again = sample;
    again.data = encode(*first);
    CHECK(again.data.find("\"x_extra\":1") != std::string::npos);
    const auto second = decode(again);
    REQUIRE(second.has_value());
    CHECK(*second == *first);
    CHECK(encode(*second) == again.data);
  }
}

// The record with `data` in place of its own.
inline journal::Record with_data(journal::Record record, std::string data) {
  record.data = std::move(data);
  return record;
}


inline int allocation_count = 0;
inline int failing_allocation = 0;

inline void* allocate_or_fail(size_t size) {
  return ++allocation_count == failing_allocation ? nullptr : std::malloc(size);
}

// Whichever one cJSON allocation fails, `encode` gives an empty text, never a shorter one.
template <class Encode>
void check_no_partial_encode(Encode encode) {
  const std::string whole = encode();
  REQUIRE_FALSE(whole.empty());
  cJSON_Hooks hooks{allocate_or_fail, std::free};
  for (int n = 1;; ++n) {
    allocation_count = 0;
    failing_allocation = n;
    cJSON_InitHooks(&hooks);
    const std::string data = encode();
    cJSON_InitHooks(nullptr);
    CAPTURE(n);
    if (allocation_count < n) {  // every allocation has had its turn
      CHECK(data == whole);
      break;
    }
    CHECK(data.empty());
  }
}

}  // namespace test_support
