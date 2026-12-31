#include "sync/model/sync_wire.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "record_test_support.h"
#include "shared/model/json.h"

namespace {

using test_support::read_protocol_file;

constexpr const char* kWriterHex = "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1";
constexpr const char* kDbId = "db0000000000000000000000000000d1";

journal::WriterId get_fixture_writer() { return *journal::RecordId::parse_hex(kWriterHex); }

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

bool is_same_json(const std::string& a, const std::string& b) {
  const auto first = shared::parse_json(a);
  const auto second = shared::parse_json(b);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  return cJSON_Compare(first->get(), second->get(), true) != 0;
}

}  // namespace

TEST_CASE("sync_wire.push_body_matches_the_fixture") {
  const std::string fixture = read_protocol_file("fixtures/push-request.json");
  const auto json = shared::parse_json(fixture);
  REQUIRE(json.has_value());
  std::vector<journal::Record> records;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, shared::get_json_array(json->get(), "records")) {
    const auto record = journal::decode_record_json(shared::to_json_text(*item));
    REQUIRE(record.has_value());
    records.push_back(*record);
  }
  REQUIRE(records.size() == 3);
  CHECK(is_same_json(server_sync::encode_push_body(get_fixture_writer(), 1798106400000, records), fixture));
}

TEST_CASE("sync_wire.push_reply_reads_the_fixture") {
  const std::string fixture = read_protocol_file("fixtures/push-response.json");
  const auto reply = server_sync::parse_push_reply(fixture);
  REQUIRE(reply.has_value());
  CHECK(reply->acked_seq == 3);
  CHECK(reply->stored == 3);
  CHECK(reply->kept == 0);
  CHECK(reply->future == 0);
  CHECK(reply->server_time_ms == 1798106400000);
  CHECK(reply->db_id == kDbId);

  const auto old_server = server_sync::parse_push_reply(
      R"({"acked_seq":3,"stored":3,"kept":0,"future":0,"server_time_ms":1798106400000})");
  REQUIRE(old_server.has_value());
  CHECK(old_server->db_id.empty());

  const auto is_refused = [](const std::string& body) {
    const auto result = server_sync::parse_push_reply(body);
    return !result && result.error() == shared::Error::protocol_invalid;
  };
  CHECK(is_refused(replaced(fixture, "\"acked_seq\": 3", "\"acked_seq\":-1")));
  CHECK(is_refused(replaced(fixture, "\"stored\": 3", "\"stored\": 1.5")));
  CHECK(is_refused(replaced(fixture, "\"kept\": 0", "\"kept\": 3000000000")));
  CHECK(is_refused(replaced(fixture, "\"future\"", "\"other\"")));
  CHECK(is_refused(replaced(fixture, "\"server_time_ms\": 1798106400000", "\"server_time_ms\": \"now\"")));
  // A db_id the journal's marks would refuse never leaves the codec.
  CHECK(is_refused(replaced(fixture, kDbId, "DB0000000000000000000000000000D1")));
  CHECK(is_refused(replaced(fixture, kDbId, std::string(65, 'a'))));
  CHECK(is_refused(replaced(fixture, std::string("\"") + kDbId + "\"", "7")));
  CHECK(is_refused("[]"));
  CHECK(is_refused("not json"));
}

TEST_CASE("sync_wire.changes_reply_reads_the_fixture") {
  const std::string fixture = read_protocol_file("fixtures/changes-response.json");
  const auto page = server_sync::parse_changes_reply(fixture);
  REQUIRE(page.has_value());
  REQUIRE(page->records.size() == 3);
  for (const journal::Record& record : page->records) {
    CHECK(record.seq == 0);
    CHECK(record.writer == get_fixture_writer());
  }
  CHECK(page->records[0].kind == journal::RecordKind::session);
  CHECK(page->next == 26);
  CHECK_FALSE(page->more);
  CHECK(page->db_id == kDbId);
  CHECK(page->skipped_count == 0);

  const std::string first_id = "\"id\": \"51000000000000000000000000000001\"";
  for (const char* bad : {"\"id\": \"XYZ\"", "\"id\": \"00000000000000000000000000000000\""}) {
    CAPTURE(bad);  // neither can be appended to the journal
    const auto skipped = server_sync::parse_changes_reply(replaced(fixture, first_id, bad));
    REQUIRE(skipped.has_value());
    CHECK(skipped->records.size() == 2);
    CHECK(skipped->skipped_count == 1);
    CHECK(skipped->next == 26);
  }

  const auto with_seq = server_sync::parse_changes_reply(replaced(fixture, first_id, first_id + ",\"seq\":4"));
  REQUIRE(with_seq.has_value());
  REQUIRE(with_seq->records.size() == 3);
  CHECK(with_seq->records[0].seq == 0);

  const auto old_server = server_sync::parse_changes_reply(R"({"records":[],"next":0,"more":false})");
  REQUIRE(old_server.has_value());
  CHECK(old_server->db_id.empty());

  for (const std::string& body :
       {std::string(R"({"next":0,"more":false})"), std::string(R"({"records":[],"more":false})"),
        std::string(R"({"records":[],"next":-1,"more":false})"), std::string(R"({"records":[],"next":0})"),
        std::string(R"({"records":[],"next":0,"more":false,"db_id":"xyz"})"), std::string("{")}) {
    CAPTURE(body);
    const auto result = server_sync::parse_changes_reply(body);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == shared::Error::protocol_invalid);
  }
}

TEST_CASE("sync_wire.error_body_reads_a_record_fault") {
  const auto fault = server_sync::parse_api_error(read_protocol_file("fixtures/error-invalid-record.json"));
  REQUIRE(fault.has_value());
  CHECK(fault->error == "invalid_record");
  CHECK(fault->detail == "bad_id");
  CHECK(fault->index == 57);

  const auto plain = server_sync::parse_api_error(R"({"error":"unauthorized","detail":"no token"})");
  REQUIRE(plain.has_value());
  CHECK_FALSE(plain->index.has_value());
  const auto bad_index = server_sync::parse_api_error(R"({"error":"invalid_record","detail":"bad_id","index":-1})");
  REQUIRE(bad_index.has_value());
  CHECK_FALSE(bad_index->index.has_value());

  CHECK_FALSE(server_sync::parse_api_error("").has_value());
  CHECK_FALSE(server_sync::parse_api_error("<html>").has_value());
  CHECK_FALSE(server_sync::parse_api_error(R"({"detail":"x"})").has_value());
}

TEST_CASE("sync_wire.pair_body_and_reply") {
  CHECK(is_same_json(server_sync::encode_pair_body("042917", "SIBYL 4848S040"),
                     read_protocol_file("fixtures/pair-request.json")));

  const std::string fixture = read_protocol_file("fixtures/pair-response.json");
  const std::string token = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
  const auto reply = server_sync::parse_pair_reply(fixture);
  REQUIRE(reply.has_value());
  CHECK(reply->token == token);
  CHECK(reply->device_id == 1);

  for (const std::string& body :
       {replaced(fixture, token, token.substr(1)), replaced(fixture, token, "A" + token.substr(1)),
        replaced(fixture, "\"token\"", "\"other\""), replaced(fixture, "\"device_id\": 1", "\"device_id\": -1")}) {
    const auto result = server_sync::parse_pair_reply(body);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == shared::Error::protocol_invalid);
  }
}

TEST_CASE("sync_wire.changes_path") {
  CHECK(server_sync::make_changes_path(25, 100, get_fixture_writer()) ==
        std::string("/api/v1/changes?since=25&limit=100&exclude_writer=") + kWriterHex);
}

TEST_CASE("sync wire: the push reply's change_no") {
  const auto reply = server_sync::parse_push_reply(
      R"({"acked_seq":3,"stored":3,"kept":0,"future":0,"server_time_ms":1798106400000,"db_id":")" +
      std::string(kDbId) + R"(","change_no":26})");
  REQUIRE(reply.has_value());
  CHECK(reply->change_no == 26);
  // An older server: none.
  const auto old_server = server_sync::parse_push_reply(
      R"({"acked_seq":3,"stored":3,"kept":0,"future":0,"server_time_ms":1798106400000})");
  REQUIRE(old_server.has_value());
  CHECK_FALSE(old_server->change_no.has_value());
  CHECK_FALSE(server_sync::parse_push_reply(
                  R"({"acked_seq":3,"stored":3,"kept":0,"future":0,"server_time_ms":1,"change_no":-1})")
                  .has_value());
}
