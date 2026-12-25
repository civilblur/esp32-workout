// DemoSyncServer against the Contract: the same fixtures as the real server's tests (protocol/fixtures/).
#include "demo/demo_sync_server.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "fakes/fake_scheduler.h"
#include "journal/model/seed_records.h"
#include "record_test_support.h"
#include "shared/model/json.h"
#include "sync/model/sync_wire.h"

namespace {

using test_support::read_protocol_file;
using Reply = shared::Result<shared::HttpResponse>;

constexpr const char* kBase = "http://192.168.8.178:8787";
constexpr const char* kWriterHex = "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1";

journal::RecordId make_id(const std::string& hex) { return *journal::RecordId::parse_hex(hex); }

struct Rig {
  FakeScheduler scheduler;
  demo::DemoSyncServer server{scheduler};
  std::string token;

  std::optional<Reply> send(shared::HttpMethod method, const std::string& path, const std::string& body = "",
                            const std::string& bearer = "") {
    std::optional<Reply> reply;
    shared::HttpRequest request;
    request.url = kBase + path;
    request.method = method;
    request.body = body;
    request.bearer_token = bearer;
    server.send_request(std::move(request), [&reply](Reply result) { reply = std::move(result); });
    return reply;
  }
  // The reply's status and body; status 0 when none arrived.
  shared::HttpResponse answer(shared::HttpMethod method, const std::string& path, const std::string& body = "",
                              const std::string& bearer = "") {
    const auto reply = send(method, path, body, bearer);
    REQUIRE(reply.has_value());
    return reply->has_value() ? **reply : shared::HttpResponse{};
  }
  shared::HttpResponse push(const std::string& body) {
    if (token.empty()) token = server.issue_token();
    return answer(shared::HttpMethod::post, "/api/v1/sync", body, token);
  }
  shared::HttpResponse pull(const std::string& query) {
    if (token.empty()) token = server.issue_token();
    return answer(shared::HttpMethod::get, "/api/v1/changes" + query, "", token);
  }
  shared::HttpResponse pair(const std::string& code) {
    return answer(shared::HttpMethod::post, "/api/v1/pair", server_sync::encode_pair_body(code, "SIBYL 4848S040"));
  }
};

bool is_same_json(const std::string& a, const std::string& b) {
  const auto first = shared::parse_json(a);
  const auto second = shared::parse_json(b);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  return cJSON_Compare(first->get(), second->get(), true) != 0;
}

std::string get_fault(const shared::HttpResponse& response) {
  const auto fault = server_sync::parse_api_error(response.body);
  REQUIRE(fault.has_value());
  return fault->error + "/" + (fault->error == "invalid_record" ? fault->detail : "") +
         (fault->index ? "@" + std::to_string(*fault->index) : "");
}

journal::Record make_record(int32_t number, const std::string& writer_hex = kWriterHex) {
  journal::Record record;
  char hex[33];
  std::snprintf(hex, sizeof hex, "%032x", static_cast<unsigned>(0x5e000000 + number));
  record.id = make_id(hex);
  record.kind = journal::RecordKind::set;
  record.kind_name = "set";
  record.changed_at_ms = 1797872520000 + number;
  record.writer = make_id(writer_hex);
  record.seq = static_cast<uint64_t>(number);
  record.data = R"({"reps":8})";
  return record;
}

std::string make_push(const std::vector<journal::Record>& records, const std::string& writer_hex = kWriterHex) {
  return server_sync::encode_push_body(make_id(writer_hex), 1798106400000, records);
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

}  // namespace

TEST_CASE("demo_sync_server.pair_with_the_code") {
  Rig rig;
  const auto wrong = rig.pair("000000");
  CHECK(wrong.status_code == 401);
  CHECK(get_fault(wrong) == "bad_code/");

  const auto paired = rig.answer(shared::HttpMethod::post, "/api/v1/pair",
                                 read_protocol_file("fixtures/pair-request.json"));
  CHECK(paired.status_code == 201);
  const auto reply = server_sync::parse_pair_reply(paired.body);  // 64 lower-case hex
  REQUIRE(reply.has_value());
  CHECK(reply->device_id == 1);
  CHECK(rig.answer(shared::HttpMethod::get, "/api/v1/changes", "", reply->token).status_code == 200);
  CHECK(rig.pair("042917").status_code == 401);  // used

  rig.server.pairing_code = "111222";
  for (int i = 0; i < 4; ++i) CHECK(rig.pair("000000").status_code == 401);
  CHECK(rig.pair("111222").status_code == 201);
  rig.server.pairing_code = "333444";
  for (int i = 0; i < 5; ++i) CHECK(rig.pair("000000").status_code == 401);
  CHECK(rig.pair("333444").status_code == 401);  // voided by the 5th wrong one

  const auto unnamed = rig.answer(shared::HttpMethod::post, "/api/v1/pair", server_sync::encode_pair_body("1", ""));
  CHECK(unnamed.status_code == 422);
  CHECK(get_fault(unnamed) == "bad_name/");
}

TEST_CASE("demo_sync_server.push_needs_a_token") {
  Rig rig;
  const std::string body = read_protocol_file("fixtures/push-request.json");
  for (const std::string& bearer : {std::string{}, std::string(64, 'a')}) {
    const auto reply = rig.answer(shared::HttpMethod::post, "/api/v1/sync", body, bearer);
    CHECK(reply.status_code == 401);
    CHECK(get_fault(reply) == "unauthorized/");
    CHECK(rig.answer(shared::HttpMethod::get, "/api/v1/changes", "", bearer).status_code == 401);
  }
  CHECK(rig.server.get_last_change_no() == 22);

  rig.token = rig.server.issue_token();
  rig.server.revoke();
  CHECK(rig.push(body).status_code == 401);
  const auto paired = server_sync::parse_pair_reply(rig.pair("042917").body);
  REQUIRE(paired.has_value());
  rig.token = paired->token;
  CHECK(rig.push(body).status_code == 200);
}

TEST_CASE("demo_sync_server.starts_with_the_seed_records") {
  Rig rig;
  const auto records = rig.server.get_records();
  const auto seeds = journal::get_seed_records();
  REQUIRE(records.size() == 22);
  REQUIRE(seeds.size() == 22);
  for (size_t i = 0; i < seeds.size(); ++i) CHECK(records[i].id == seeds[i].id);
  CHECK(rig.server.get_last_change_no() == 22);
  const auto page = server_sync::parse_changes_reply(rig.pull("?since=0&limit=100").body);
  REQUIRE(page.has_value());
  CHECK(page->records.size() == 22);
  CHECK(page->skipped_count == 0);
  CHECK(page->next == 22);
}

TEST_CASE("demo_sync_server.push_acks_the_batch") {
  Rig rig;
  const auto reply = rig.push(read_protocol_file("fixtures/push-request.json"));
  CHECK(reply.status_code == 200);
  CHECK(is_same_json(reply.body, read_protocol_file("fixtures/push-response.json")));
  CHECK(rig.server.get_db_id() == "db0000000000000000000000000000d1");
  CHECK(rig.server.get_records().size() == 25);
  CHECK(rig.server.get_last_change_no() == 25);
  // The three records come back as the Contract's pull reply: change numbers 23 to 25, no seq.
  const auto pulled = rig.pull("?since=22");
  CHECK(pulled.status_code == 200);
  CHECK(is_same_json(pulled.body, read_protocol_file("fixtures/changes-response.json")));
}

TEST_CASE("demo_sync_server.future_records_are_counted") {
  Rig rig;
  rig.server.server_time_ms = 1797872520000 - 300000 + 1;  // record 1 is at …520001: 300000 ahead, not over
  const auto reply = server_sync::parse_push_reply(rig.push(make_push({make_record(1), make_record(2)})).body);
  REQUIRE(reply.has_value());
  CHECK(reply->future == 1);
  CHECK(reply->server_time_ms == rig.server.server_time_ms);
}

TEST_CASE("demo_sync_server.resend_bumps_nothing") {
  Rig rig;
  const std::string body = read_protocol_file("fixtures/push-request.json");
  rig.push(body);
  const auto reply = server_sync::parse_push_reply(rig.push(body).body);
  REQUIRE(reply.has_value());
  CHECK(reply->acked_seq == 3);
  CHECK(reply->stored == 0);
  CHECK(reply->kept == 3);
  CHECK(rig.server.get_last_change_no() == 25);
}

TEST_CASE("demo_sync_server.conflicts_fixture") {
  const auto cases = shared::parse_json(read_protocol_file("fixtures/conflicts.json"));
  REQUIRE(cases.has_value());
  const auto read_version = [](const cJSON* item, const char* key) {
    const cJSON* version = cJSON_GetObjectItemCaseSensitive(item, key);
    journal::Record record = make_record(1, *shared::get_json_string(version, "writer"));
    record.changed_at_ms = static_cast<int64_t>(*shared::get_json_number(version, "changed_at_ms"));
    record.is_approx = *shared::get_json_bool(version, "approx");
    return record;
  };
  int count = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, cases->get()) {
    CAPTURE(*shared::get_json_string(item, "name"));
    Rig rig;
    const journal::Record stored = read_version(item, "stored");
    journal::Record incoming = read_version(item, "incoming");
    incoming.data = R"({"reps":9})";
    const bool wins = *shared::get_json_bool(item, "incoming_wins");
    CHECK(rig.push(make_push({stored}, stored.writer.to_hex())).status_code == 200);
    const auto reply = server_sync::parse_push_reply(rig.push(make_push({incoming}, incoming.writer.to_hex())).body);
    REQUIRE(reply.has_value());
    CHECK(reply->stored == (wins ? 1 : 0));
    CHECK(rig.server.get_records().back().data == (wins ? incoming.data : stored.data));
    CHECK(rig.server.get_last_change_no() == (wins ? 24 : 23));
    ++count;
  }
  CHECK(count == 8);
}

TEST_CASE("demo_sync_server.record_faults_give_the_index") {
  Rig rig;
  std::vector<journal::Record> records;
  for (int i = 1; i <= 58; ++i) records.push_back(make_record(i));
  const std::string bad = replaced(make_push(records), records[57].id.to_hex(), "XYZ");
  const auto reply = rig.push(bad);
  CHECK(reply.status_code == 422);
  CHECK(is_same_json(reply.body, read_protocol_file("fixtures/error-invalid-record.json")));

  const std::string good = make_push({make_record(1), make_record(2)});
  const std::string second = "\"seq\":2,\"hidden\":false,\"data\":{\"reps\":8}";
  const std::vector<std::pair<std::string, std::string>> faults{
      {replaced(good, "\"set\",\"changed_at_ms\":1797872520002", "\"Set\",\"changed_at_ms\":1797872520002"),
       "invalid_record/bad_kind@1"},
      {replaced(good, "1797872520002", "-1"), "invalid_record/bad_time@1"},
      {replaced(good, "\"seq\":2", "\"seq\":0"), "invalid_record/bad_seq@1"},
      {replaced(good, "\"seq\":2", "\"seq\":1"), "invalid_record/seq_order@1"},
      {replaced(good, second, "\"seq\":2,\"hidden\":false,\"data\":[]"), "invalid_record/bad_data@1"},
      {replaced(good, second, "\"seq\":2,\"hidden\":false,\"data\":{\"a\":\"" + std::string(16384, 'x') + "\"}"),
       "invalid_record/data_too_large@1"},
  };
  for (const auto& [body, fault] : faults) {
    CAPTURE(fault);
    const auto refused = rig.push(body);
    CHECK(refused.status_code == 422);
    CHECK(get_fault(refused) == fault);
  }
  const auto other_writer = rig.push(make_push({make_record(1)}, std::string(32, 'e')));
  CHECK(get_fault(other_writer) == "invalid_record/writer_mismatch@0");
  CHECK(rig.server.get_last_change_no() == 22);
}

TEST_CASE("demo_sync_server.batch_and_body_faults") {
  Rig rig;
  const auto check = [&rig](const std::string& body, int32_t status, const std::string& fault) {
    CAPTURE(fault);
    const auto reply = rig.push(body);
    CHECK(reply.status_code == status);
    CHECK(get_fault(reply) == fault);
  };
  std::vector<journal::Record> many;
  for (int i = 1; i <= 101; ++i) many.push_back(make_record(i));
  check(make_push(many), 413, "batch_too_large/");
  check(std::string(1048577, ' '), 413, "batch_too_large/");
  check(make_push({}), 422, "empty_batch/");
  const std::string seed_writer(32, '0');
  check(make_push({make_record(1, seed_writer)}, seed_writer), 422, "bad_writer/");
  check("", 415, "not_json/");
  check("{", 400, "bad_json/");
  check("{}", 422, "bad_json/");
  check(replaced(make_push({make_record(1)}), "\"hidden\":false,", ""), 422, "bad_json/");

  rig.server.add_web_record(make_record(9));
  const std::string web_writer = rig.server.get_records().back().writer.to_hex();
  check(make_push({make_record(1, web_writer)}, web_writer), 422, "bad_writer/");
  CHECK(rig.server.get_last_change_no() == 23);
}

TEST_CASE("demo_sync_server.refused_id_gives_its_index") {
  Rig rig;
  rig.server.refused_id = make_record(2).id;
  const auto reply = rig.push(make_push({make_record(1), make_record(2), make_record(3)}));
  CHECK(reply.status_code == 422);
  CHECK(get_fault(reply) == "invalid_record/bad_data@1");
  CHECK(rig.server.get_last_change_no() == 22);  // all or nothing
}

TEST_CASE("demo_sync_server.changes_pages_and_excludes") {
  Rig rig;
  for (int i = 1; i <= 250; ++i) rig.server.add_web_record(make_record(i));
  const auto records = rig.server.get_records();
  REQUIRE(records.size() == 272);
  const journal::WriterId web_writer = records.back().writer;
  CHECK(web_writer != make_id(kWriterHex));  // stored as the web app's, not as given
  CHECK(records.back().seq == 0);

  const auto read_page = [&rig](int64_t since, const std::string& more_query = "") {
    const auto page = server_sync::parse_changes_reply(
        rig.pull("?since=" + std::to_string(since) + "&limit=100" + more_query).body);
    REQUIRE(page.has_value());
    CHECK(page->db_id == rig.server.get_db_id());
    return *page;
  };
  const auto first = read_page(22);
  CHECK(first.records.size() == 100);
  CHECK(first.next == 122);
  CHECK(first.more);
  const auto second = read_page(first.next);
  CHECK(second.next == 222);
  CHECK(second.more);
  const auto third = read_page(second.next);
  CHECK(third.records.size() == 50);
  CHECK(third.next == 272);
  CHECK_FALSE(third.more);
  const auto after = read_page(third.next);
  CHECK(after.records.empty());
  CHECK(after.next == 272);

  const auto excluded = read_page(22, "&exclude_writer=" + web_writer.to_hex());
  CHECK(excluded.records.empty());
  CHECK(excluded.next == 122);
  CHECK(excluded.more);

  const auto defaults = server_sync::parse_changes_reply(rig.pull("").body);
  REQUIRE(defaults.has_value());
  CHECK(defaults->next == 200);

  const std::vector<std::pair<std::string, std::string>> faults{{"?since=abc", "bad_query/"},
                                                                {"?since=-1", "bad_since/"},
                                                                {"?limit=0", "bad_limit/"},
                                                                {"?limit=501", "bad_limit/"},
                                                                {"?exclude_writer=x", "bad_writer/"}};
  for (const auto& [query, fault] : faults) {
    CAPTURE(query);
    const auto reply = rig.pull(query);
    CHECK(reply.status_code == 400);
    CHECK(get_fault(reply) == fault);
  }
}

TEST_CASE("demo_sync_server.restore_changes_the_db_id") {
  Rig rig;
  const auto snapshot = rig.server.take_snapshot();
  const std::string first = rig.server.get_db_id();
  rig.push(read_protocol_file("fixtures/push-request.json"));
  rig.server.restore(snapshot);
  const std::string second = rig.server.get_db_id();
  CHECK(second != first);
  CHECK(rig.server.get_records().size() == 22);
  CHECK(rig.server.get_last_change_no() == 22);
  rig.server.restore(snapshot);
  CHECK(rig.server.get_db_id() != second);
  CHECK(rig.server.get_db_id() != first);
}

TEST_CASE("demo_sync_server.unstable_db_id_changes_in_every_reply") {
  Rig rig;
  rig.server.has_unstable_db_id = true;
  const auto pushed = server_sync::parse_push_reply(rig.push(make_push({make_record(1)})).body);
  const auto pulled = server_sync::parse_changes_reply(rig.pull("").body);
  const auto again = server_sync::parse_changes_reply(rig.pull("").body);
  REQUIRE(pushed.has_value());
  REQUIRE(pulled.has_value());
  REQUIRE(again.has_value());
  CHECK(pushed->db_id != pulled->db_id);
  CHECK(pulled->db_id != again->db_id);
}

TEST_CASE("demo_sync_server.lost_reply_still_stores") {
  Rig rig;
  rig.token = rig.server.issue_token();
  rig.server.lose_next_reply();
  const auto lost = rig.send(shared::HttpMethod::post, "/api/v1/sync",
                             read_protocol_file("fixtures/push-request.json"), rig.token);
  REQUIRE(lost.has_value());
  REQUIRE_FALSE(lost->has_value());
  CHECK(lost->error() == shared::Error::network_unreachable);
  CHECK(rig.server.get_last_change_no() == 25);
  CHECK(rig.pull("").status_code == 200);  // only the one
}

TEST_CASE("demo_sync_server.unreachable_fails_without_effect") {
  Rig rig;
  rig.token = rig.server.issue_token();
  const std::string body = read_protocol_file("fixtures/push-request.json");
  rig.server.is_reachable = false;
  const auto reply = rig.send(shared::HttpMethod::post, "/api/v1/sync", body, rig.token);
  REQUIRE(reply.has_value());
  REQUIRE_FALSE(reply->has_value());
  CHECK(reply->error() == shared::Error::network_unreachable);
  CHECK(rig.server.get_last_change_no() == 22);
  CHECK(rig.server.get_request_lines().empty());

  rig.server.is_reachable = true;
  rig.server.fail_next(2, 500);
  for (int i = 0; i < 2; ++i) {
    const auto failed = rig.push(body);
    CHECK(failed.status_code == 500);
    CHECK(get_fault(failed) == "internal/");
  }
  CHECK(rig.server.get_last_change_no() == 22);
  CHECK(rig.push(body).status_code == 200);
}

TEST_CASE("demo_sync_server.delayed_reply_comes_on_the_scheduler") {
  Rig rig;
  rig.token = rig.server.issue_token();
  rig.server.reply_delay_ms = 50;
  std::optional<Reply> reply;
  shared::HttpRequest request;
  request.url = std::string(kBase) + "/api/v1/sync";
  request.method = shared::HttpMethod::post;
  request.body = read_protocol_file("fixtures/push-request.json");
  request.bearer_token = rig.token;
  rig.server.send_request(std::move(request), [&reply](Reply result) { reply = std::move(result); });
  CHECK(rig.server.get_last_change_no() == 25);  // committed on arrival
  rig.scheduler.advance_ms(49);
  CHECK_FALSE(reply.has_value());
  rig.scheduler.advance_ms(1);
  REQUIRE(reply.has_value());
  CHECK(reply->has_value());
}

TEST_CASE("demo_sync_server.keeps_the_http_client_contract") {
  Rig rig;
  const std::string token = rig.server.issue_token();
  const auto send = [&](size_t max_bytes, const std::string& bearer) {
    std::optional<Reply> reply;
    shared::HttpRequest request;
    request.url = std::string(kBase) + "/api/v1/changes";
    request.max_bytes = max_bytes;
    request.bearer_token = bearer;
    rig.server.send_request(std::move(request), [&reply](Reply result) { reply = std::move(result); });
    REQUIRE(reply.has_value());
    return *reply;
  };
  const Reply too_large = send(10, token);
  REQUIRE_FALSE(too_large.has_value());
  CHECK(too_large.error() == shared::Error::too_large);
  const Reply refused = send(10, "");
  REQUIRE(refused.has_value());
  CHECK(refused->status_code == 401);
  CHECK(refused->body.empty());

  bool is_answered = false;
  shared::HttpRequest unwanted;
  unwanted.url = std::string(kBase) + "/api/v1/changes";
  unwanted.is_wanted = [] { return false; };
  const size_t before = rig.server.get_request_lines().size();
  rig.server.send_request(std::move(unwanted), [&is_answered](Reply) { is_answered = true; });
  CHECK_FALSE(is_answered);
  CHECK(rig.server.get_request_lines().size() == before);
}

TEST_CASE("demo_sync_server.request_lines_hold_no_body_or_header") {
  Rig rig;
  rig.pair("042917");
  rig.push(read_protocol_file("fixtures/push-request.json"));
  rig.pull("?since=0&limit=100");
  CHECK(rig.answer(shared::HttpMethod::get, "/api/v1/nothing").status_code == 404);
  CHECK(rig.answer(shared::HttpMethod::get, "/api/v1/sync").status_code == 405);
  CHECK(rig.server.get_request_lines() ==
        std::vector<std::string>{"POST /api/v1/pair", "POST /api/v1/sync", "GET /api/v1/changes?since=0&limit=100",
                                 "GET /api/v1/nothing", "GET /api/v1/sync"});
}
