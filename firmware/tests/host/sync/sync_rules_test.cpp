#include "sync/model/sync_rules.h"

#include <doctest/doctest.h>

#include <expected>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "journal/service/journal.h"
#include "record_test_support.h"

namespace {

using server_sync::ChunkStep;
using server_sync::PairResult;
using server_sync::PullVerdict;
using server_sync::PushVerdict;

constexpr const char* kDbA = "a0000000000000000000000000000001";
constexpr const char* kDbB = "b0000000000000000000000000000002";
constexpr const char* kToken = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

shared::Result<shared::HttpResponse> make_reply(int32_t status, std::string body) {
  shared::HttpResponse response;
  response.status_code = status;
  response.body = std::move(body);
  return response;
}

shared::Result<shared::HttpResponse> make_failure(shared::Error error) { return std::unexpected(error); }

std::string make_push_body(uint64_t acked_seq, const std::string& db_id) {
  std::string body = R"({"acked_seq":)" + std::to_string(acked_seq) +
                     R"(,"stored":1,"kept":0,"future":0,"server_time_ms":1798106400000)";
  if (!db_id.empty()) body += R"(,"db_id":")" + db_id + R"(")";
  return body + "}";
}

std::string make_record_fault(int32_t index) {
  return R"({"error":"invalid_record","detail":"bad_data","index":)" + std::to_string(index) + "}";
}

std::string make_changes_body(int64_t next, bool more, const std::string& db_id) {
  std::string body = R"({"records":[],"next":)" + std::to_string(next) + R"(,"more":)" + (more ? "true" : "false");
  if (!db_id.empty()) body += R"(,"db_id":")" + db_id + R"(")";
  return body + "}";
}

journal::Record make_pulled(uint8_t last_byte) {
  journal::Record record;
  record.id.bytes[0] = 0xab;
  record.id.bytes[15] = last_byte;
  record.kind = journal::RecordKind::set;
  record.kind_name = "set";
  record.changed_at_ms = 1000 + last_byte;
  record.writer.bytes.fill(0xd1);
  return record;
}

std::vector<journal::Record> make_pulled_page(size_t count) {
  std::vector<journal::Record> records;
  for (size_t i = 0; i < count; ++i) records.push_back(make_pulled(static_cast<uint8_t>(i + 1)));
  return records;
}

const shared::Result<void> kAppended{};
shared::Result<void> make_append_error(shared::Error error) { return std::unexpected(error); }

}  // namespace

// --- sizes and waits

TEST_CASE("sync_rules.sizes_and_times") {
  CHECK(server_sync::kPushBatchMax == 50);
  CHECK(server_sync::kPullLimit == 100);
  CHECK(server_sync::kPulledChunkMax == 25);
  CHECK(server_sync::kCycleEveryMs == 900'000);
  CHECK(server_sync::kOutboxCheckMs == 30'000);
  CHECK(server_sync::kLinkUpDelayMs == 2'000);
  CHECK(server_sync::kBusyRetryMs == 1'000);
  CHECK(server_sync::kReplyDeadlineMs == 60'000);
  CHECK(server_sync::kRefusedRetryMs == 900'000);
  CHECK(server_sync::kPushReplyMaxBytes == 4'096);
  CHECK(server_sync::kChangesReplyMaxBytes == 1'048'576);
  CHECK(server_sync::kPairReplyMaxBytes == 4'096);
}

TEST_CASE("sync_rules.retry_delays") {
  CHECK(server_sync::get_retry_delay_ms(1) == 30'000);
  CHECK(server_sync::get_retry_delay_ms(2) == 60'000);
  CHECK(server_sync::get_retry_delay_ms(3) == 120'000);
  CHECK(server_sync::get_retry_delay_ms(4) == 300'000);
  CHECK(server_sync::get_retry_delay_ms(5) == 900'000);
  CHECK(server_sync::get_retry_delay_ms(6) == 900'000);
  CHECK(server_sync::get_retry_delay_ms(1'000'000) == 900'000);
  CHECK(server_sync::get_retry_delay_ms(0) == 30'000);
  CHECK(server_sync::get_retry_delay_ms(-3) == 30'000);
}

TEST_CASE("sync_rules.a_db_id_that_changes_on_every_reply_backs_off") {
  CHECK(server_sync::get_db_change_delay_ms(1) == 0);  // a restored backup: resend at once
  CHECK(server_sync::get_db_change_delay_ms(2) == 30'000);
  CHECK(server_sync::get_db_change_delay_ms(3) == 60'000);
  CHECK(server_sync::get_db_change_delay_ms(7) == 900'000);
  CHECK(server_sync::get_db_change_delay_ms(0) == 0);
}

TEST_CASE("sync_rules.marks_are_written_before_a_push_of_records_made_since_the_last_marks_write") {
  CHECK(server_sync::must_write_marks_before_push(8, 7));
  CHECK(!server_sync::must_write_marks_before_push(7, 7));
  CHECK(!server_sync::must_write_marks_before_push(5, 7));
  CHECK(server_sync::must_write_marks_before_push(1, 0));
}

// --- judge_push

TEST_CASE("sync_rules.push_without_a_response_retries") {
  const auto judgement = server_sync::judge_push(make_failure(shared::Error::network_unreachable), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::retry);
}

TEST_CASE("sync_rules.push_401_is_unpaired") {
  const auto judgement =
      server_sync::judge_push(make_reply(401, R"({"error":"unauthorized","detail":"x"})"), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::unpaired);
}

TEST_CASE("sync_rules.push_unparsable_2xx_retries") {
  const auto judgement = server_sync::judge_push(make_reply(200, R"({"acked_seq":)"), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::retry);
}

TEST_CASE("sync_rules.push_reply_from_another_database_is_db_changed") {
  const auto judgement = server_sync::judge_push(make_reply(200, make_push_body(7, kDbA)), kDbB, 7, 5);
  CHECK(judgement.verdict == PushVerdict::db_changed);
  CHECK(judgement.db_id == kDbA);
}

TEST_CASE("sync_rules.push_adopts_the_first_db_id_without_a_reset") {
  const auto judgement = server_sync::judge_push(make_reply(200, make_push_body(7, kDbA)), "", 7, 5);
  CHECK(judgement.verdict == PushVerdict::acked);
  CHECK(judgement.acked_seq == 7);
  CHECK(judgement.db_id == kDbA);
}

TEST_CASE("sync_rules.push_reply_without_a_db_id_keeps_the_known_one") {
  const auto judgement = server_sync::judge_push(make_reply(200, make_push_body(7, "")), kDbB, 7, 5);
  CHECK(judgement.verdict == PushVerdict::acked);
  CHECK(judgement.db_id == kDbB);
}

TEST_CASE("sync_rules.push_ack_above_the_batch_acks_the_batch_only") {
  const auto judgement = server_sync::judge_push(make_reply(200, make_push_body(9, kDbA)), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::acked);
  CHECK(judgement.acked_seq == 7);
}

TEST_CASE("sync_rules.push_short_ack_retries_instead_of_resending_in_a_tight_loop") {
  const auto judgement = server_sync::judge_push(make_reply(200, make_push_body(5, kDbA)), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::retry);
  CHECK(judgement.code == "short_ack");
}

TEST_CASE("sync_rules.push_any_2xx_is_a_reply") {
  CHECK(server_sync::judge_push(make_reply(201, make_push_body(7, kDbA)), kDbA, 7, 5).verdict == PushVerdict::acked);
}

TEST_CASE("sync_rules.push_record_fault_inside_the_batch_resends_the_records_before_it") {
  const auto judgement = server_sync::judge_push(make_reply(422, make_record_fault(2)), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::resend_first);
  CHECK(judgement.first_count == 2);
}

TEST_CASE("sync_rules.push_record_fault_at_index_0_skips_that_record") {
  const auto judgement = server_sync::judge_push(make_reply(422, make_record_fault(0)), kDbA, 7, 5);
  CHECK(judgement.verdict == PushVerdict::skip_first);
  CHECK(judgement.code == "bad_data");
}

TEST_CASE("sync_rules.push_record_fault_past_the_batch_is_refused") {
  CHECK(server_sync::judge_push(make_reply(422, make_record_fault(5)), kDbA, 7, 5).verdict == PushVerdict::refused);
  CHECK(server_sync::judge_push(make_reply(422, R"({"error":"invalid_record","detail":"bad_data"})"), kDbA, 7, 5)
            .verdict == PushVerdict::refused);
}

TEST_CASE("sync_rules.push_batch_fault_is_refused_with_its_code") {
  const auto too_large =
      server_sync::judge_push(make_reply(413, R"({"error":"batch_too_large","detail":"x"})"), kDbA, 7, 5);
  CHECK(too_large.verdict == PushVerdict::refused);
  CHECK(too_large.code == "batch_too_large");
  const auto no_body = server_sync::judge_push(make_reply(404, ""), kDbA, 7, 5);
  CHECK(no_body.verdict == PushVerdict::refused);
  CHECK(no_body.code == "status 404");
}

TEST_CASE("sync_rules.push_other_faults_are_refused_with_their_code") {
  const auto not_json = server_sync::judge_push(make_reply(415, R"({"error":"not_json","detail":"x"})"), kDbA, 7, 5);
  CHECK(not_json.verdict == PushVerdict::refused);
  CHECK(not_json.code == "not_json");
  const auto bad_writer =
      server_sync::judge_push(make_reply(422, R"({"error":"bad_writer","detail":"x"})"), kDbA, 7, 5);
  CHECK(bad_writer.verdict == PushVerdict::refused);
  CHECK(bad_writer.code == "bad_writer");
  const auto empty_batch =
      server_sync::judge_push(make_reply(422, R"({"error":"empty_batch","detail":"x"})"), kDbA, 7, 5);
  CHECK(empty_batch.verdict == PushVerdict::refused);
  CHECK(empty_batch.code == "empty_batch");
}

TEST_CASE("sync_rules.no_response_names_its_error_for_the_log") {
  CHECK(server_sync::judge_push(make_failure(shared::Error::network_unreachable), kDbA, 7, 5).code ==
        "network_unreachable");
  CHECK(server_sync::judge_pull(make_failure(shared::Error::network_unreachable), kDbA, 0).code ==
        "network_unreachable");
}

TEST_CASE("sync_rules.push_busy_or_failing_server_retries") {
  CHECK(server_sync::judge_push(make_reply(503, ""), kDbA, 7, 5).verdict == PushVerdict::retry);
  CHECK(server_sync::judge_push(make_reply(500, R"({"error":"internal","detail":"x"})"), kDbA, 7, 5).verdict ==
        PushVerdict::retry);
  CHECK(server_sync::judge_push(make_reply(429, ""), kDbA, 7, 5).verdict == PushVerdict::retry);
}

// --- judge_pull

TEST_CASE("sync_rules.pull_too_large_shrinks_other_failures_retry") {
  CHECK(server_sync::judge_pull(make_failure(shared::Error::too_large), kDbA, 0).verdict == PullVerdict::shrink);
  CHECK(server_sync::judge_pull(make_failure(shared::Error::network_unreachable), kDbA, 0).verdict ==
        PullVerdict::retry);
}

TEST_CASE("sync_rules.pull_401_is_unpaired") {
  CHECK(server_sync::judge_pull(make_reply(401, ""), kDbA, 0).verdict == PullVerdict::unpaired);
}

TEST_CASE("sync_rules.pull_a_cut_page_shrinks") {
  CHECK(server_sync::judge_pull(make_reply(200, R"({"records":[)"), kDbA, 0).verdict == PullVerdict::shrink);
}

TEST_CASE("sync_rules.pull_the_fixture_page") {
  const auto judgement =
      server_sync::judge_pull(make_reply(200, test_support::read_protocol_file("fixtures/changes-response.json")),
                              "db0000000000000000000000000000d1", 0);
  CHECK(judgement.verdict == PullVerdict::page);
  CHECK(!judgement.page.records.empty());
}

TEST_CASE("sync_rules.pull_page_adopts_the_first_db_id") {
  const auto judgement = server_sync::judge_pull(make_reply(200, make_changes_body(30, false, kDbA)), "", 10);
  CHECK(judgement.verdict == PullVerdict::page);
  CHECK(judgement.db_id == kDbA);
  CHECK(judgement.page.next == 30);
}

TEST_CASE("sync_rules.pull_page_without_a_db_id_keeps_the_known_one") {
  const auto judgement = server_sync::judge_pull(make_reply(200, make_changes_body(30, false, "")), kDbB, 10);
  CHECK(judgement.verdict == PullVerdict::page);
  CHECK(judgement.db_id == kDbB);
}

TEST_CASE("sync_rules.pull_page_from_another_database_is_db_changed") {
  const auto judgement = server_sync::judge_pull(make_reply(200, make_changes_body(30, false, kDbA)), kDbB, 10);
  CHECK(judgement.verdict == PullVerdict::db_changed);
  CHECK(judgement.db_id == kDbA);
}

// A restored backup: its change numbers may be below the cursor, so the database check comes before bad_next.
TEST_CASE("sync_rules.pull_from_another_database_wins_over_bad_next") {
  const auto judgement = server_sync::judge_pull(make_reply(200, make_changes_body(3, true, kDbA)), kDbB, 10);
  CHECK(judgement.verdict == PullVerdict::db_changed);
  CHECK(judgement.db_id == kDbA);
}

TEST_CASE("sync_rules.pull_page_that_makes_no_progress_is_refused") {
  const auto stuck = server_sync::judge_pull(make_reply(200, make_changes_body(10, true, kDbA)), kDbA, 10);
  CHECK(stuck.verdict == PullVerdict::refused);
  CHECK(stuck.code == "bad_next");
  const auto backwards = server_sync::judge_pull(make_reply(200, make_changes_body(9, false, kDbA)), kDbA, 10);
  CHECK(backwards.verdict == PullVerdict::refused);
  CHECK(backwards.code == "bad_next");
  // Nothing new, nothing more: an ordinary empty page.
  CHECK(server_sync::judge_pull(make_reply(200, make_changes_body(10, false, kDbA)), kDbA, 10).verdict ==
        PullVerdict::page);
}

TEST_CASE("sync_rules.pull_busy_or_failing_server_retries_other_statuses_are_refused") {
  CHECK(server_sync::judge_pull(make_reply(503, ""), kDbA, 0).verdict == PullVerdict::retry);
  CHECK(server_sync::judge_pull(make_reply(429, ""), kDbA, 0).verdict == PullVerdict::retry);
  const auto bad_since =
      server_sync::judge_pull(make_reply(400, R"({"error":"bad_since","detail":"x"})"), kDbA, 0);
  CHECK(bad_since.verdict == PullVerdict::refused);
  CHECK(bad_since.code == "bad_since");
  CHECK(server_sync::judge_pull(make_reply(405, ""), kDbA, 0).code == "status 405");
}

TEST_CASE("sync_rules.pull_limit_shrinks_to_one_then_stops") {
  CHECK(server_sync::get_shrunk_limit(100) == 50);
  CHECK(server_sync::get_shrunk_limit(3) == 1);
  CHECK(server_sync::get_shrunk_limit(2) == 1);
  CHECK(!server_sync::get_shrunk_limit(1).has_value());
}

// --- judge_pair

TEST_CASE("sync_rules.pair_replies") {
  CHECK(server_sync::judge_pair(make_failure(shared::Error::network_unreachable)).result == PairResult::no_server);
  const auto paired = server_sync::judge_pair(
      make_reply(201, std::string(R"({"token":")") + kToken + R"(","device_id":1})"));
  CHECK(paired.result == PairResult::paired);
  CHECK(paired.token == kToken);
  CHECK(server_sync::judge_pair(make_reply(201, R"({"token":"short","device_id":1})")).result == PairResult::failed);
  // 401 bad_code is the server's one answer for a wrong, expired, used or missing code (protocol/README.md).
  CHECK(server_sync::judge_pair(make_reply(401, R"({"error":"bad_code","detail":"x"})")).result ==
        PairResult::wrong_code);
  CHECK(server_sync::judge_pair(make_reply(422, R"({"error":"bad_name","detail":"x"})")).result ==
        PairResult::failed);
  CHECK(server_sync::judge_pair(make_reply(503, "")).result == PairResult::failed);
  CHECK(server_sync::judge_pair(make_reply(401, "")).token.empty());
}

// --- pulled chunks

TEST_CASE("sync_rules.pulled_records_go_in_chunks_of_25") {
  server_sync::PulledChunks chunks(make_pulled_page(60));
  CHECK(chunks.get_chunk().size() == 25);
  CHECK(chunks.on_appended(kAppended) == ChunkStep::next);
  CHECK(chunks.get_chunk().size() == 25);
  CHECK(chunks.get_chunk().front().id == make_pulled(26).id);
  CHECK(chunks.on_appended(kAppended) == ChunkStep::next);
  CHECK(chunks.get_chunk().size() == 10);
  CHECK(!chunks.is_done());
  CHECK(chunks.on_appended(kAppended) == ChunkStep::next);
  CHECK(chunks.is_done());
  CHECK(chunks.get_chunk().empty());
  CHECK(chunks.get_skipped_count() == 0);
}

TEST_CASE("sync_rules.an_empty_page_is_done_at_once") {
  const server_sync::PulledChunks chunks({});
  CHECK(chunks.is_done());
  CHECK(chunks.get_chunk().empty());
}

// The journal refuses a whole append for one record (journal input_invalid): a pulled id with this device's prefix and
// a counter above its own, or a record that wouldn't read back. That chunk goes one by one, the record is skipped and
// counted, and the page still ends, so its cursor moves.
TEST_CASE("sync_rules.a_refused_pulled_record_is_skipped_and_the_page_still_ends") {
  server_sync::PulledChunks chunks(make_pulled_page(30));
  CHECK(chunks.on_appended(make_append_error(shared::Error::input_invalid)) == ChunkStep::split);
  for (uint8_t i = 1; i <= 25; ++i) {
    const auto chunk = chunks.get_chunk();
    REQUIRE(chunk.size() == 1);
    CHECK(chunk.front().id == make_pulled(i).id);
    const auto result = i == 7 ? make_append_error(shared::Error::input_invalid) : kAppended;
    CHECK(chunks.on_appended(result) == ChunkStep::next);
  }
  CHECK(chunks.get_chunk().size() == 5);  // back to whole chunks after the refused one
  CHECK(chunks.on_appended(kAppended) == ChunkStep::next);
  CHECK(chunks.is_done());
  CHECK(chunks.get_skipped_count() == 1);
  REQUIRE(chunks.get_skipped_ids().size() == 1);
  CHECK(chunks.get_skipped_ids().front() == make_pulled(7).id);
}

TEST_CASE("sync_rules.a_page_of_refused_records_still_ends") {
  server_sync::PulledChunks chunks(make_pulled_page(2));
  CHECK(chunks.on_appended(make_append_error(shared::Error::input_invalid)) == ChunkStep::split);
  CHECK(chunks.on_appended(make_append_error(shared::Error::input_invalid)) == ChunkStep::next);
  CHECK(chunks.on_appended(make_append_error(shared::Error::input_invalid)) == ChunkStep::next);
  CHECK(chunks.is_done());
  CHECK(chunks.get_skipped_count() == 2);
}

TEST_CASE("sync_rules.a_busy_or_failed_append_repeats_the_same_chunk") {
  server_sync::PulledChunks chunks(make_pulled_page(30));
  CHECK(chunks.on_appended(make_append_error(shared::Error::busy)) == ChunkStep::retry_busy);
  CHECK(chunks.get_chunk().size() == 25);
  CHECK(chunks.get_chunk().front().id == make_pulled(1).id);
  CHECK(chunks.on_appended(make_append_error(shared::Error::storage_failed)) == ChunkStep::retry);
  CHECK(chunks.get_chunk().front().id == make_pulled(1).id);
  CHECK(chunks.on_appended(make_append_error(shared::Error::storage_full)) == ChunkStep::journal_full);
  CHECK(chunks.get_chunk().front().id == make_pulled(1).id);
  CHECK(!chunks.is_done());
  CHECK(chunks.get_skipped_count() == 0);
}

TEST_CASE("sync_rules.a_busy_single_record_is_not_skipped") {
  server_sync::PulledChunks chunks(make_pulled_page(3));
  CHECK(chunks.on_appended(make_append_error(shared::Error::input_invalid)) == ChunkStep::split);
  CHECK(chunks.on_appended(make_append_error(shared::Error::busy)) == ChunkStep::retry_busy);
  CHECK(chunks.get_chunk().front().id == make_pulled(1).id);
  CHECK(chunks.get_skipped_count() == 0);
}

// The same against a real journal: a pulled id with this device's prefix and a counter it never made fails the whole
// chunk; the chunk then goes one by one and every other record reaches flash.
TEST_CASE("sync_rules.a_pulled_id_with_this_devices_prefix_above_its_counter_is_skipped") {
  demo::MemoryJournalFiles files;
  journal::Journal journal{files, false};
  const journal::WriterId own = *journal::RecordId::parse_hex("c3c3c3c3c3c3c3c3c3c3c3c3c3c3c3c3");
  REQUIRE(journal.open([&] { return own; }, [](const journal::Record&) {}).has_value());
  std::vector<journal::Record> page = make_pulled_page(30);
  page[6].id = *journal::RecordId::parse_hex("c3c3c3c3c3c3c3c38000000000000000");
  server_sync::PulledChunks chunks(page);
  size_t written = 0;
  int32_t append_count = 0;
  while (!chunks.is_done() && append_count < 100) {
    ++append_count;
    const auto appended = journal.append(chunks.get_chunk(), journal::AppendKind::pulled);
    if (appended) written += appended->size();
    const ChunkStep step = chunks.on_appended(appended ? shared::Result<void>{}
                                                       : shared::Result<void>{std::unexpected(appended.error())});
    CHECK((step == ChunkStep::next || step == ChunkStep::split));
  }
  CHECK(chunks.is_done());
  CHECK(written == 29);
  CHECK(append_count == 1 + 25 + 1);  // the refused chunk, its records one by one, then the last 5
  REQUIRE(chunks.get_skipped_ids().size() == 1);
  CHECK(chunks.get_skipped_ids().front() == page[6].id);
}

TEST_CASE("sync_rules.server_codes_are_checked_before_they_reach_a_log") {
  const auto push_code = [](int32_t status, const std::string& body) {
    return server_sync::judge_push(make_reply(status, body), kDbA, 5, 5).code;
  };
  const auto fault = [](const std::string& code, int32_t index) {
    return R"({"error":"invalid_record","detail":")" + code + R"(","index":)" + std::to_string(index) + "}";
  };
  // A good code passes.
  CHECK(push_code(422, fault("bad_data", 0)) == "bad_data");
  CHECK(push_code(422, R"({"error":"bad_writer","detail":"writer is not a usable id"})") == "bad_writer");
  CHECK(push_code(503, R"({"error":"internal","detail":"x"})") == "internal");
  CHECK(push_code(422, fault(std::string(32, 'a'), 0)) == std::string(32, 'a'));
  // A newline, too long, upper case, a space: unknown_code.
  CHECK(push_code(422, fault("bad\\ndata", 0)) == "unknown_code");
  CHECK(push_code(422, fault(std::string(200, 'a'), 0)) == "unknown_code");
  CHECK(push_code(422, fault(std::string(33, 'a'), 2)) == "unknown_code");
  CHECK(push_code(422, fault("Bad_Data", 0)) == "unknown_code");
  CHECK(push_code(400, R"({"error":"bad json","detail":""})") == "unknown_code");
  CHECK(push_code(400, R"({"error":"","detail":""})") == "unknown_code");
  CHECK(push_code(500, R"({"error":"x\r\ninjected"})") == "unknown_code");
  // No error body: the status.
  CHECK(push_code(502, "<html>bad gateway</html>") == "status 502");
  CHECK(push_code(500, "") == "status 500");
  // The pull's codes go the same way.
  CHECK(server_sync::judge_pull(make_reply(400, R"({"error":"BAD_SINCE"})"), kDbA, 0).code == "unknown_code");
  CHECK(server_sync::judge_pull(make_reply(400, R"({"error":"bad_since"})"), kDbA, 0).code == "bad_since");
  // A fault code that isn't one still leaves the verdict to the index.
  CHECK(server_sync::judge_push(make_reply(422, fault("Bad\\nX", 0)), kDbA, 5, 5).verdict == PushVerdict::skip_first);
}
