#include "journal/model/record_line.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "shared/model/json.h"

using journal::Record;
using journal::RecordId;
using journal::RecordKind;

namespace {

Record make_record(RecordKind kind) {
  Record record;
  record.id = RecordId::parse_hex("5e000000000000000000000000000001").value();
  record.kind = kind;
  record.kind_name = std::string(journal::to_kind_name(kind));
  record.changed_at_ms = 1797872520000;
  record.writer = RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value();
  record.seq = 2;
  record.data = R"({"name":"say \"é\"","reps":8})";
  return record;
}

void check_equal(const Record& a, const Record& b) {
  CHECK(a.id == b.id);
  CHECK(a.kind == b.kind);
  CHECK(a.kind_name == b.kind_name);
  CHECK(a.changed_at_ms == b.changed_at_ms);
  CHECK(a.is_approx == b.is_approx);
  CHECK(a.writer == b.writer);
  CHECK(a.seq == b.seq);
  CHECK(a.is_hidden == b.is_hidden);
  CHECK(a.data == b.data);
}

std::string strip_newline(std::string line) {
  REQUIRE_FALSE(line.empty());
  REQUIRE(line.back() == '\n');
  line.pop_back();
  return line;
}

std::string read_protocol_file(const std::filesystem::path& path) {
  std::ifstream file{path};
  REQUIRE(file.good());
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

}  // namespace

TEST_CASE("journal.record_id_hex") {
  const auto id = RecordId::parse_hex("0123456789abcdef0123456789abcdef");
  REQUIRE(id.has_value());
  CHECK(id->bytes[0] == 0x01);
  CHECK(id->bytes[15] == 0xef);
  CHECK(id->to_hex() == "0123456789abcdef0123456789abcdef");
  CHECK_FALSE(RecordId::parse_hex("0123456789ABCDEF0123456789abcdef").has_value());
  CHECK_FALSE(RecordId::parse_hex("0123456789abcdef0123456789abcde").has_value());
  CHECK_FALSE(RecordId::parse_hex("0123456789abcdef0123456789abcdeg").has_value());
}

TEST_CASE("journal.kind_names") {
  for (const char* name :
       {"exercise", "routine", "rotation", "settings", "weight_chip", "handle", "session", "set", "ha_settings",
        "trigger"}) {
    CHECK(journal::to_kind_name(journal::parse_kind_name(name)) == name);
  }
  CHECK(journal::parse_kind_name("plate") == RecordKind::other);
  CHECK(journal::parse_kind_name("other") == RecordKind::other);
}

TEST_CASE("journal.round_trip") {
  for (const RecordKind kind :
       {RecordKind::exercise, RecordKind::routine, RecordKind::rotation, RecordKind::settings, RecordKind::weight_plate,
        RecordKind::handle, RecordKind::session, RecordKind::set, RecordKind::ha_settings, RecordKind::trigger}) {
    for (const uint64_t seq : {uint64_t{0}, uint64_t{1} << 40}) {
      for (const bool flag : {false, true}) {
        Record record = make_record(kind);
        record.seq = seq;
        record.is_approx = flag;
        record.is_hidden = flag;
        const auto decoded = journal::decode_record_line(strip_newline(journal::encode_record_line(record)));
        REQUIRE(decoded.has_value());
        check_equal(*decoded, record);
      }
    }
  }
}

TEST_CASE("journal.line_is_the_envelope_and_a_crc") {
  Record record = make_record(RecordKind::set);
  record.data = R"({"reps":8})";
  const std::string line = journal::encode_record_line(record);
  const std::string json =
      R"({"id":"5e000000000000000000000000000001","kind":"set","changed_at_ms":1797872520000,"approx":false,)"
      R"("writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","seq":2,"hidden":false,"data":{"reps":8}})";
  char crc[9];
  std::snprintf(crc, sizeof crc, "%08x", static_cast<unsigned>(journal::crc32(json)));
  CHECK(line == json + " " + crc + "\n");

  record.seq = 0;
  CHECK(journal::encode_record_line(record).find("seq") == std::string::npos);
}

TEST_CASE("journal.unknown_kind_is_other_and_round_trips") {
  Record record = make_record(RecordKind::other);
  record.kind_name = "heart_rate";
  const std::string line = journal::encode_record_line(record);
  const auto decoded = journal::decode_record_line(strip_newline(line));
  REQUIRE(decoded.has_value());
  CHECK(decoded->kind == RecordKind::other);
  CHECK(decoded->kind_name == "heart_rate");
  CHECK(journal::encode_record_line(*decoded) == line);
}

TEST_CASE("journal.crc32_is_ieee") { CHECK(journal::crc32("123456789") == 0xcbf43926U); }

TEST_CASE("journal.crc_detects_a_changed_byte") {
  std::string line = strip_newline(journal::encode_record_line(make_record(RecordKind::set)));
  const size_t at = line.find("1797872520000");
  REQUIRE(at != std::string::npos);
  line[at] = '2';  // still good JSON
  CHECK(journal::decode_record_line(line).error() == shared::Error::protocol_invalid);
}

TEST_CASE("journal.cut_line_fails") {
  const std::string line = strip_newline(journal::encode_record_line(make_record(RecordKind::set)));
  for (size_t length = 0; length < line.size(); ++length) {
    CAPTURE(length);
    CHECK_FALSE(journal::decode_record_line(std::string_view(line).substr(0, length)).has_value());
  }
}

TEST_CASE("journal.bad_envelopes_are_protocol_invalid") {
  const std::string good =
      R"({"id":"5e000000000000000000000000000001","kind":"set","changed_at_ms":1,"approx":false,)"
      R"("writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","hidden":false,"data":{}})";
  REQUIRE(journal::decode_record_json(good).has_value());
  const auto with = [&](std::string_view from, std::string_view to) {
    std::string text = good;
    const size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
    return text;
  };
  for (const std::string& text : {
           std::string("not json"),
           std::string("[]"),
           with("5e000000000000000000000000000001", "5e"),
           with("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1", "D1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1"),
           with(R"("id")", R"("di")"),
           with(R"("kind":"set")", R"("kind":"")"),
           with(R"("changed_at_ms":1)", R"("changed_at_ms":-1)"),
           with(R"("changed_at_ms":1)", R"("changed_at_ms":1e300)"),
           with(R"("changed_at_ms":1)", R"("changed_at_ms":"1")"),
           with(R"("approx":false,)", ""),
           with(R"("hidden":false,)", ""),
           with(R"("hidden":false,)", R"("hidden":false,"seq":-2,)"),
           with(R"("data":{})", R"("data":[])"),
           with(R"(,"data":{})", ""),
       }) {
    CAPTURE(text);
    const auto decoded = journal::decode_record_json(text);
    REQUIRE_FALSE(decoded.has_value());
    CHECK(decoded.error() == shared::Error::protocol_invalid);
  }
}

TEST_CASE("journal.conflicts_fixture") {
  const auto cases = shared::parse_json(read_protocol_file(PROTOCOL_DIR "/fixtures/conflicts.json"));
  REQUIRE(cases.has_value());
  const auto read = [](const cJSON* node) {
    Record record;
    record.changed_at_ms = static_cast<int64_t>(shared::get_json_number(node, "changed_at_ms").value());
    record.is_approx = shared::get_json_bool(node, "approx").value();
    record.writer = RecordId::parse_hex(shared::get_json_string(node, "writer").value()).value();
    return record;
  };
  int count = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, cases->get()) {
    CAPTURE(shared::get_json_string(item, "name").value());
    CHECK(journal::is_newer(read(cJSON_GetObjectItemCaseSensitive(item, "incoming")),
                            read(cJSON_GetObjectItemCaseSensitive(item, "stored"))) ==
          shared::get_json_bool(item, "incoming_wins").value());
    ++count;
  }
  CHECK(count == 8);
}

// Fixtures are <kind>.json or <kind>-<variant>.json, at least one of every kind.
TEST_CASE("journal.protocol_fixtures_decode") {
  std::set<RecordKind> kinds;
  for (const auto& entry : std::filesystem::directory_iterator(PROTOCOL_DIR "/fixtures/records")) {
    CAPTURE(entry.path().string());
    REQUIRE(entry.path().extension() == ".json");
    const auto decoded = journal::decode_record_json(read_protocol_file(entry.path()));
    REQUIRE(decoded.has_value());
    CHECK(decoded->kind != RecordKind::other);
    const std::string stem = entry.path().stem().string();
    CHECK(decoded->kind_name == stem.substr(0, stem.find('-')));
    kinds.insert(decoded->kind);
  }
  // Every kind comes before `other`.
  CHECK(kinds.size() == static_cast<size_t>(RecordKind::other));
}

TEST_CASE("record_line.json_is_the_line_without_crc") {
  const Record record = make_record(RecordKind::set);
  const std::string line = journal::encode_record_line(record);
  const std::string json = journal::encode_record_json(record);
  CHECK(line.size() == json.size() + 10);  // a space, 8 of CRC, the newline
  CHECK(line.substr(0, json.size()) == json);
  CHECK(json.back() == '}');
  const auto decoded = journal::decode_record_json(json);
  REQUIRE(decoded.has_value());
  check_equal(*decoded, record);
}
