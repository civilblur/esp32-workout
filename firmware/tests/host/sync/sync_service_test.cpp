#include "sync/service/sync_service.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "sync/model/sync_wire.h"
#include "sync/ui/sync_status_text.h"
#include "sync_test_support.h"

using server_sync::PairResult;
using server_sync::SyncState;
using sync_test::SyncRig;

namespace {

constexpr uint64_t kHourMs = 3'600'000;

bool is_token(const std::string& text) {
  return text.size() == 64 &&
         std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string make_pull_line(int64_t since) {
  return "GET " + server_sync::make_changes_path(since, server_sync::kPullLimit, sync_test::make_device_writer());
}

const session::LoggedSet* find_set(const SyncRig& rig, const journal::RecordId& id) {
  for (const session::LoggedSet& set : rig.training->get_state().sets) {
    if (set.id == id) return &set;
  }
  return nullptr;
}

}  // namespace

TEST_CASE("sync.not_paired_sends_nothing") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  rig.log_set();
  rig.advance(kHourMs);
  CHECK(rig.http.requests.empty());
  CHECK(rig.service->get_status().state == SyncState::not_paired);
}

TEST_CASE("sync.pair_stores_the_token_and_syncs") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  rig.log_set();
  CHECK(rig.pair() == PairResult::paired);
  CHECK(is_token(rig.store.read_string("token").value_or("")));
  CHECK(rig.has_log("sync: paired"));
  REQUIRE(rig.http.requests.size() >= 1);
  CHECK(rig.http.requests.front().line == "POST /api/v1/pair");
  CHECK(rig.http.requests.front().priority == shared::HttpPriority::interactive);
  rig.advance(3'000);
  CHECK(rig.count_own_on_server() == 2);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::synced);
  CHECK(status.waiting_count == 0);
  CHECK(status.synced_at_unix_s == sync_test::kStartMs / 1000);  // the cycle ran at once
}

TEST_CASE("sync.wrong_code_is_wrong_code") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  CHECK(rig.pair("000000") == PairResult::wrong_code);
  CHECK_FALSE(rig.store.read_string("token").has_value());
  CHECK(rig.service->get_status().state == SyncState::not_paired);
  CHECK(rig.has_log("sync: pairing refused"));
}

TEST_CASE("sync.no_server_is_no_server") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  rig.server.is_reachable = false;
  CHECK(rig.pair() == PairResult::no_server);
  CHECK_FALSE(rig.store.read_string("token").has_value());
  CHECK(rig.has_log("sync: no server"));
}

TEST_CASE("sync.pair_without_address_fails") {
  SyncRig rig;
  rig.link_up();
  CHECK(rig.pair() == PairResult::failed);
  CHECK(rig.http.requests.empty());
}

TEST_CASE("sync.unsaved_token_fails_the_pairing") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  rig.store.set_refusing(true);
  CHECK(rig.pair() == PairResult::failed);
  CHECK(rig.has_log("sync: token not saved: storage_failed"));
  CHECK(rig.service->get_status().state == SyncState::not_paired);
}

TEST_CASE("sync.logged_set_goes_within_30_s") {
  SyncRig rig;
  rig.pair_and_sync();
  const auto set = rig.log_set();
  rig.advance(30'000);
  CHECK(rig.is_on_server(set.id));
  CHECK(rig.is_on_server(set.session_id));
  CHECK(rig.get_marks().acked_seq == 2);
}

TEST_CASE("sync.pushes_in_batches_of_50") {
  SyncRig rig;
  rig.add_own(120);
  rig.pair_and_sync();
  std::vector<size_t> batches;
  for (const auto& sent : rig.http.requests) {
    if (sent.line == "POST /api/v1/sync") batches.push_back(sent.record_count);
  }
  CHECK(batches == std::vector<size_t>{50, 50, 20});
  CHECK(rig.get_marks().acked_seq == 120);
  CHECK(rig.count_own_on_server() == 120);
}

TEST_CASE("sync.lost_reply_resends_without_duplicates") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set_unsent();
  rig.server.lose_next_reply();
  const int64_t change_before = rig.server.get_last_change_no();
  REQUIRE(rig.advance_until([&] { return rig.http.count("POST /api/v1/sync") == 1; }, 30'000));
  CHECK(rig.get_marks().acked_seq == 0);
  CHECK(rig.service->get_status().state == SyncState::offline);
  CHECK(rig.server.get_last_change_no() == change_before + 2);  // the server stored the batch
  rig.advance(29'000);
  CHECK(rig.get_marks().acked_seq == 0);
  CHECK(rig.http.count("POST /api/v1/sync") == 1);
  rig.advance(1'500);
  CHECK(rig.http.count("POST /api/v1/sync") == 2);
  CHECK(rig.get_marks().acked_seq == 2);
  CHECK(rig.has_log("sync: pushed 2, acked 2, stored 0, kept 2"));
  CHECK(rig.server.get_last_change_no() == change_before + 2);  // the resend changed nothing
  CHECK(rig.count_own_on_server() == 2);
}

TEST_CASE("sync.restart_before_the_ack_resends_harmlessly") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set_unsent();
  rig.server.reply_delay_ms = 1'000;
  REQUIRE(rig.advance_until([&] { return rig.http.count("POST /api/v1/sync") == 1; }, 30'000));
  rig.files.set_failing(true);  // the ack's marks write fails
  rig.advance(5'000);
  CHECK(rig.has_log("sync: marks not saved: storage_failed"));
  CHECK(rig.get_marks().acked_seq == 0);
  rig.files.set_failing(false);
  const auto months = rig.read_months();

  rig.server.reply_delay_ms = 0;
  rig.restart();
  rig.advance(3'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 2);
  CHECK(rig.has_log("sync: pushed 2, acked 2, stored 0, kept 2"));
  CHECK(rig.get_marks().acked_seq == 2);
  CHECK(rig.read_months() == months);
}

TEST_CASE("sync.offline_backs_off") {
  SyncRig rig;
  rig.log_set();
  rig.pair_before_start();
  rig.server.is_reachable = false;
  rig.link_up();
  rig.advance(2'400'000);
  std::vector<uint64_t> times;
  for (const auto& sent : rig.http.requests) {
    if (sent.line == "POST /api/v1/sync") times.push_back(sent.at_ms);
  }
  CHECK(rig.http.count("GET /api/v1/device") == times.size());  // each unanswered push asks whether still paired
  CHECK(times == std::vector<uint64_t>{2'000, 32'000, 92'000, 212'000, 512'000, 1'412'000, 2'312'000});
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::offline);
  CHECK(server_sync::make_status_word(status) == "2 WAITING");
  CHECK(rig.has_log("sync: unreachable (network_unreachable), next in 30 s"));
  CHECK(rig.has_log("sync: unreachable (network_unreachable), next in 900 s"));
}

TEST_CASE("sync.sync_now_ends_a_backoff") {
  SyncRig rig;
  rig.pair_before_start();
  rig.server.is_reachable = false;
  rig.link_up();
  rig.advance(3'000);
  REQUIRE(rig.service->get_status().state == SyncState::offline);
  rig.server.is_reachable = true;
  rig.sync_now();
  CHECK(rig.service->get_status().state == SyncState::synced);
}

TEST_CASE("sync.bad_record_does_not_block") {
  SyncRig rig;
  const auto ids = rig.add_own(5);
  rig.server.refused_id = ids[2];
  rig.pair_and_sync();
  std::vector<size_t> batches;
  for (const auto& sent : rig.http.requests) {
    if (sent.line == "POST /api/v1/sync") batches.push_back(sent.record_count);
  }
  CHECK(batches == std::vector<size_t>{5, 2, 3, 2});  // 1-5 refused at 3, then 1-2, then 3-5 refused at 3, then 4-5
  CHECK(rig.is_on_server(ids[0]));
  CHECK(rig.is_on_server(ids[1]));
  CHECK_FALSE(rig.is_on_server(ids[2]));
  CHECK(rig.is_on_server(ids[3]));
  CHECK(rig.is_on_server(ids[4]));
  CHECK(rig.service->get_status().refused_record_count == 1);
  CHECK(rig.get_marks().acked_seq == 5);
  CHECK(rig.read_months().find(ids[2].to_hex()) != std::string::npos);  // still in the journal
  CHECK(rig.has_log("sync: record 3 refused: bad_data"));
  for (const std::string& line : rig.log_lines) CHECK(line.find('{') == std::string::npos);
}

TEST_CASE("sync.revoked_token_stops") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.revoke();
  rig.log_set();
  rig.advance(30'000);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::not_paired);
  CHECK(status.is_rejected);
  CHECK(rig.has_log("sync: token refused: not paired"));
  const size_t sent = rig.http.requests.size();
  rig.advance(kHourMs);
  CHECK(rig.http.requests.size() == sent);
  rig.service->sync_now();
  rig.settle();
  CHECK(rig.http.requests.size() == sent);
}

TEST_CASE("sync.pull_applies_web_changes") {
  SyncRig rig;
  rig.pair_and_sync();
  const auto logged = rig.log_set();
  session::LoggedSet web = logged;
  web.id = sync_test::make_web_id(1);
  web.set_number = 2;
  rig.server.add_web_record({.id = web.id,
                             .kind = journal::RecordKind::set,
                             .changed_at_ms = rig.get_now_ms(),
                             .data = session::encode_set_data(web)});
  rig.sync_now();
  const auto* pulled = find_set(rig, web.id);
  REQUIRE(pulled != nullptr);
  CHECK(pulled->set_number == 2);
  const std::string months = rig.read_months();
  const size_t at = months.find(web.id.to_hex());
  REQUIRE(at != std::string::npos);
  const size_t start = months.rfind('\n', at) + 1;
  const std::string line = months.substr(start, months.find('\n', at) - start);
  CHECK(line.find("\"writer\":\"ebebebebebebebebebebebebebebebeb\"") != std::string::npos);
  CHECK(line.find("\"seq\"") == std::string::npos);
  CHECK(rig.get_marks().pull_cursor == rig.server.get_last_change_no());
}

// The app holds back its redraws while this is true: one per pull, not one per appended chunk.
TEST_CASE("sync.is_pulling_only_while_pages_come") {
  SyncRig rig;
  rig.add_web(1, 150);  // two pages
  std::vector<bool> at_pull;
  std::vector<bool> at_push;
  rig.http.after_reply = [&](const std::string& line) {
    if (line.starts_with("GET /api/v1/changes")) at_pull.push_back(rig.service->is_pulling());
    if (line.starts_with("POST /api/v1/sync")) at_push.push_back(rig.service->is_pulling());
  };
  CHECK_FALSE(rig.service->is_pulling());
  rig.add_own(1);
  rig.set_address();
  rig.link_up();
  REQUIRE(rig.pair() == server_sync::PairResult::paired);
  rig.advance(3'000);
  CHECK(at_pull == std::vector<bool>{true, true});
  CHECK(at_push == std::vector<bool>{false});
  CHECK_FALSE(rig.service->is_pulling());
}

TEST_CASE("sync.second_pull_writes_nothing") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.add_web(1, 3);
  rig.sync_now();
  const auto sizes = rig.get_month_sizes();
  REQUIRE_FALSE(sizes.empty());
  // The same server again under a new database id: the whole history comes a second time, the 3 included.
  rig.server.restore(rig.server.take_snapshot());
  rig.sync_now();
  CHECK(rig.has_log("sync: pulled 26, stored 0, cursor 26"));
  CHECK(rig.get_month_sizes() == sizes);
}

TEST_CASE("sync.pull_pages_by_100") {
  SyncRig rig;
  rig.add_web(1, 250);
  REQUIRE(rig.server.get_last_change_no() == 273);
  rig.pair_and_sync();
  std::vector<std::string> pulls;
  for (const auto& sent : rig.http.requests) {
    if (sent.line.starts_with("GET /api/v1/changes")) pulls.push_back(sent.line);
  }
  CHECK(pulls == std::vector<std::string>{make_pull_line(0), make_pull_line(100), make_pull_line(200)});
  CHECK(rig.get_marks().pull_cursor == 273);
  CHECK(rig.training->get_state().exercises.size() == 15 + 250);
}

TEST_CASE("sync.db_change_resends_and_repulls") {
  SyncRig rig;
  const auto before = rig.server.take_snapshot();
  rig.log_set();
  rig.pair_and_sync();
  REQUIRE(rig.count_own_on_server() == 2);
  const auto months = rig.read_months();
  rig.server.restore(before);
  REQUIRE(rig.count_own_on_server() == 0);
  const size_t sent = rig.http.requests.size();
  rig.sync_now();
  std::vector<std::string> lines;
  for (size_t i = sent; i < rig.http.requests.size(); ++i) lines.push_back(rig.http.requests[i].line);
  CHECK(std::ranges::count(lines, std::string("POST /api/v1/sync")) == 1);
  CHECK(std::ranges::count(lines, make_pull_line(0)) == 1);
  CHECK(rig.has_log("sync: server database changed: sending everything again"));
  CHECK(rig.count_own_on_server() == 2);
  CHECK(rig.read_months() == months);
  CHECK(rig.get_marks().db_id == rig.server.get_db_id());
  CHECK(rig.get_marks().acked_seq == 2);
  CHECK(rig.service->get_status().state == SyncState::synced);
}

TEST_CASE("sync.pull_only_device_notices_a_restore") {
  SyncRig rig;
  const auto before = rig.server.take_snapshot();
  rig.add_web(1, 3);
  rig.pair_and_sync();
  CHECK(rig.get_marks().db_id == rig.server.get_db_id());
  CHECK(rig.training->get_state().exercises.size() == 18);
  rig.server.restore(before);
  rig.add_web(4, 2);
  const size_t sent = rig.http.requests.size();
  rig.sync_now();
  bool pulled_from_0 = false;
  for (size_t i = sent; i < rig.http.requests.size(); ++i) {
    pulled_from_0 |= rig.http.requests[i].line == make_pull_line(0);
  }
  CHECK(pulled_from_0);
  const auto& exercises = rig.training->get_state().exercises;
  CHECK(exercises.size() == 20);
  CHECK(std::ranges::count(exercises, sync_test::make_web_id(5), &exercises::Exercise::id) == 1);
  CHECK(rig.get_marks().db_id == rig.server.get_db_id());
}

TEST_CASE("sync.unreadable_journal_moves_no_ack") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set_unsent();
  const auto marks = rig.get_marks();
  rig.files.set_unreadable(true);
  rig.advance(29'000);  // the retry is 30 s after the failed read
  CHECK(rig.http.count("POST /api/v1/sync") == 0);
  CHECK(rig.get_marks() == marks);
  CHECK(rig.service->get_status().state == SyncState::offline);
  CHECK(rig.has_log("sync: outbox not read: storage_failed"));
  rig.files.set_unreadable(false);
  rig.advance(30'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 1);
  CHECK(rig.get_marks().acked_seq == 2);
}

TEST_CASE("sync.old_replies_never_touch_a_new_pairing") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.revoke();
  rig.server.reply_delay_ms = 5'000;
  rig.log_set();
  REQUIRE(rig.advance_until([&] { return rig.http.count("POST /api/v1/sync") == 1; }, 30'000));  // its 401 waits
  REQUIRE(rig.service->unpair());
  rig.server.pairing_code = "123456";
  std::optional<PairResult> result;
  rig.service->pair("123456", [&result](PairResult answer) { result = answer; });
  rig.advance(20'000);
  REQUIRE(result.has_value());
  CHECK(*result == PairResult::paired);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::synced);
  CHECK_FALSE(status.is_rejected);
  CHECK_FALSE(rig.has_log("sync: token refused"));
  CHECK(rig.get_marks().acked_seq == 2);
}

TEST_CASE("sync.unstable_db_id_stops") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set();
  rig.server.has_unstable_db_id = true;
  rig.sync_now();
  CHECK(rig.http.count("POST /api/v1/sync") == 2);  // the batch, then the whole journal once again
  CHECK(rig.service->get_status().state == SyncState::refused);
  CHECK(rig.has_log("sync: refused (db_id_unstable)"));
  rig.advance(60'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 2);
}

TEST_CASE("sync.restart_between_append_and_cursor_writes_nothing") {
  SyncRig rig;
  rig.pair_and_sync();
  const auto old_meta = rig.files.read_file("meta.json").value();
  rig.add_web(1, 3);
  rig.sync_now();
  REQUIRE(rig.training->get_state().exercises.size() == 18);
  const auto months = rig.read_months();
  REQUIRE(rig.files.replace_file("meta.json", old_meta));  // the cursor write was lost
  rig.restart();
  rig.advance(3'000);
  CHECK(rig.has_log("sync: pulled 3, stored 0, cursor 26"));
  CHECK(rig.read_months() == months);
  CHECK(rig.training->get_state().exercises.size() == 18);
  CHECK(rig.get_marks().pull_cursor == 26);
}

TEST_CASE("sync.busy_store_retries_the_chunk") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.add_web(1, 1);
  bool has_logged = false;
  rig.http.after_reply = [&](const std::string& line) {
    if (has_logged || !line.starts_with("GET /api/v1/changes")) return;
    has_logged = true;  // LOG tapped while the page's reply is on its way: the journal is busy when the chunk is due
    const auto& routine = rig.training->get_state().routines.front();
    rig.training->log_set({.routine_id = routine.id,
                           .variant_index = 0,
                           .exercise_id = routine.entries.front().exercise_id,
                           .weight_g = 8000,
                           .reps = 10},
                          rig.get_record_time(), [](shared::Result<session::LoggedSet> logged) { CHECK(logged); });
  };
  rig.sync_now();
  REQUIRE(has_logged);
  const auto& exercises = rig.training->get_state().exercises;
  CHECK(std::ranges::count(exercises, sync_test::make_web_id(1), &exercises::Exercise::id) == 0);
  rig.advance(999);
  CHECK(std::ranges::count(exercises, sync_test::make_web_id(1), &exercises::Exercise::id) == 0);
  rig.advance(1);
  CHECK(std::ranges::count(rig.training->get_state().exercises, sync_test::make_web_id(1), &exercises::Exercise::id) ==
        1);
  CHECK(rig.training->get_state().sets.size() == 1);
  CHECK(rig.service->get_status().state == SyncState::synced);
}

TEST_CASE("sync.journal_full_stops_the_pull") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set();
  rig.add_web(1, 1);
  const auto cursor = rig.get_marks().pull_cursor;
  const auto usage = rig.files.get_usage().value();
  const int64_t used = usage.total_bytes - usage.free_bytes;
  rig.files.set_capacity(used + journal::kEditReserveBytes);  // a set still fits, a pulled record no more
  rig.sync_now();
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::journal_full);
  CHECK(server_sync::make_status_word(status) == "SYNC STOPPED");
  CHECK(rig.get_marks().pull_cursor == cursor);
  CHECK(rig.count_own_on_server() == 2);  // the push went
  CHECK(rig.get_marks().acked_seq == 2);
}

TEST_CASE("sync.a_check_asked_during_a_journal_full_cycle_runs_right_after") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set();
  rig.add_web(1, 1);
  const auto usage = rig.files.get_usage().value();
  rig.files.set_capacity(usage.total_bytes - usage.free_bytes + journal::kEditReserveBytes);
  rig.server.reply_delay_ms = 500;
  rig.http.after_reply = [&rig](const std::string& line) {
    if (line.starts_with("GET /api/v1/changes")) rig.server.revoke();
  };
  rig.sync_now();
  rig.service->check_server_now();
  rig.advance(5'000);
  CHECK(rig.has_log("sync: journal full"));
  CHECK(rig.service->get_status().is_rejected);
}

TEST_CASE("sync.a_check_asked_during_a_refused_cycle_runs_right_after") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.reply_delay_ms = 500;
  rig.http.next_server_time_ms = sync_test::kStartMs;
  rig.http.alter_stamped_reply = [](shared::HttpResponse& reply) { reply.status_code = 403; };
  rig.http.after_reply = [&rig](const std::string&) { rig.server.revoke(); };
  rig.sync_now();
  rig.service->check_server_now();
  rig.advance(5'000);
  CHECK(rig.has_log("sync: refused"));
  CHECK(rig.service->get_status().is_rejected);
}

TEST_CASE("sync.read_only_journal_pushes_but_never_pulls") {
  SyncRig rig;
  rig.log_set();
  rig.is_read_only = true;
  rig.pair_before_start();
  REQUIRE(rig.writer->get_status().state == journal::JournalState::read_only);
  rig.link_up();
  rig.advance(3'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 1);
  CHECK(rig.http.count("GET /api/v1/changes") == 0);
  CHECK(rig.count_own_on_server() == 2);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::paired);  // nothing was pulled, so it never says SYNCED
  CHECK(server_sync::make_status_word(status).empty());
  CHECK_FALSE(status.synced_at_unix_s.has_value());
  CHECK(status.waiting_count == 0);  // the ack stays in memory
  CHECK(rig.get_marks().acked_seq == 0);
  rig.advance(60'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 1);  // no resend in this run
}

TEST_CASE("sync.late_reply_is_dropped") {
  SyncRig rig;
  rig.log_set();
  rig.pair_before_start();
  rig.server.reply_delay_ms = 70'000;
  rig.link_up();
  rig.advance(2'000);
  REQUIRE(rig.http.count("POST /api/v1/sync") == 1);
  rig.advance(59'999);
  CHECK(rig.service->get_status().state == SyncState::paired);
  rig.advance(1);
  CHECK(rig.service->get_status().state == SyncState::offline);
  CHECK(rig.has_log("sync: unreachable (network_unreachable), next in 30 s"));
  rig.advance(12'000);  // the late reply came at 72 s
  CHECK(rig.get_marks().acked_seq == 0);
  CHECK(rig.service->get_status().state == SyncState::offline);
}

TEST_CASE("sync.logs_never_hold_the_token_or_code") {
  SyncRig rig;
  rig.log_set();
  rig.set_address();
  rig.link_up();
  REQUIRE(rig.pair() == PairResult::paired);
  const std::string token = rig.store.read_string("token").value();
  rig.add_web(1, 2);
  rig.advance(3'000);
  rig.server.revoke();
  rig.log_set();
  rig.advance(30'000);
  REQUIRE(rig.service->get_status().is_rejected);
  REQUIRE(rig.service->unpair());
  REQUIRE(rig.has_log("sync: paired"));
  REQUIRE(rig.has_log("sync: pushed"));
  REQUIRE(rig.has_log("sync: pulled"));
  REQUIRE(rig.has_log("sync: token refused"));
  for (const std::string& line : rig.log_lines) {
    CHECK(line.find(token) == std::string::npos);
    CHECK(line.find(sync_test::kCode) == std::string::npos);
    CHECK(line.find("Bearer") == std::string::npos);
    CHECK(line.find("\"data\"") == std::string::npos);
  }
}

TEST_CASE("sync.address_change_forgets_the_token") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  REQUIRE(rig.pair() == PairResult::paired);
  rig.settle();
  const auto token = rig.store.read_string("token");
  REQUIRE(token);
  CHECK(rig.service->set_server_address(sync_test::kAddress));  // the same: nothing changes
  CHECK(rig.store.read_string("token") == token);
  CHECK(rig.service->get_status().state != SyncState::not_paired);

  const server_sync::ServerAddress other{"192.168.8.179", 8787};
  CHECK(rig.service->set_server_address(other));
  CHECK_FALSE(rig.store.read_string("token").has_value());
  CHECK(rig.store.read_string("server") == "192.168.8.179:8787");
  CHECK(rig.service->get_server_address() == other);
  CHECK(rig.service->get_status().state == SyncState::not_paired);
  rig.restart();
  CHECK(rig.service->get_server_address() == other);
  CHECK(rig.service->get_status().state == SyncState::not_paired);
}

TEST_CASE("sync.unpair_keeps_the_journal_and_marks") {
  SyncRig rig;
  rig.log_set();
  rig.pair_and_sync();
  const auto marks = rig.get_marks();
  const auto months = rig.read_months();
  REQUIRE(rig.service->unpair());
  CHECK_FALSE(rig.store.read_string("token").has_value());
  CHECK(rig.store.read_string("server").has_value());
  CHECK(rig.service->get_status().state == SyncState::not_paired);
  CHECK(rig.get_marks() == marks);
  CHECK(rig.read_months() == months);
  const size_t sent = rig.http.requests.size();
  rig.log_set();  // a second set of the running session: one record
  rig.advance(kHourMs);
  CHECK(rig.http.requests.size() == sent);
  CHECK(rig.service->get_status().waiting_count == 1);
}

TEST_CASE("sync.status_changes_are_announced") {
  SyncRig rig;
  rig.pair_before_start();
  rig.settle();
  REQUIRE_FALSE(rig.announced.empty());
  CHECK(rig.announced.back().state == SyncState::paired);
  rig.link_up();
  rig.advance(3'000);
  REQUIRE(rig.announced.back() == rig.service->get_status());
  CHECK(rig.announced.back().state == SyncState::synced);
  size_t count = rig.announced.size();
  rig.advance(60'000);  // two outbox checks, nothing new
  CHECK(rig.announced.size() == count);
  rig.service->sync_now();  // never announced inside the call
  CHECK(rig.announced.size() == count);
  rig.settle();
  count = rig.announced.size();
  rig.log_set();
  rig.advance(30'000);
  CHECK(rig.announced.size() > count);
  CHECK(rig.announced.back() == rig.service->get_status());
  for (size_t i = 1; i < rig.announced.size(); ++i) CHECK(rig.announced[i] != rig.announced[i - 1]);
}

TEST_CASE("sync.refused_pulled_record_does_not_stall_the_pull") {
  SyncRig rig;
  rig.pair_and_sync();
  // A web record with this device's prefix and a counter it never made: the journal refuses it (and its chunk).
  journal::RecordId foreign = sync_test::make_device_writer();
  for (size_t i = 8; i < 16; ++i) foreign.bytes[i] = 0;
  foreign.bytes[15] = 0x77;
  rig.server.add_web_record(rig.make_web_exercise(foreign));
  rig.add_web(1, 1);
  rig.sync_now();
  const auto& exercises = rig.training->get_state().exercises;
  CHECK(std::ranges::count(exercises, sync_test::make_web_id(1), &exercises::Exercise::id) == 1);
  CHECK(std::ranges::count(exercises, foreign, &exercises::Exercise::id) == 0);
  CHECK(rig.get_marks().pull_cursor == rig.server.get_last_change_no());
  CHECK(rig.service->get_status().state == SyncState::synced);
  CHECK(rig.service->get_status().refused_record_count == 0);  // not an own record
  CHECK(rig.has_log("sync: pulled record " + foreign.to_hex() + " not stored"));
  for (const std::string& line : rig.log_lines) CHECK(line.find("\"name\"") == std::string::npos);
  const auto months = rig.read_months();
  rig.sync_now();
  CHECK(rig.read_months() == months);
}

TEST_CASE("sync.marks_go_to_flash_before_a_push") {
  SyncRig rig;
  rig.pair_and_sync();
  REQUIRE(rig.files.read_file("meta.json").value().find("\"ids\":0}") != std::string::npos);
  rig.log_set_unsent();  // ids 1 and 2
  rig.server.reply_delay_ms = 1'000;
  REQUIRE(rig.advance_until([&] { return rig.http.count("POST /api/v1/sync") == 1; }, 30'000));
  // The batch is on its way: the id counter that made its ids is on flash, so a damaged line can't make them again.
  CHECK(rig.files.read_file("meta.json").value().find("\"ids\":2}") != std::string::npos);
  CHECK(rig.get_marks().acked_seq == 0);
  rig.advance(2'000);
  CHECK(rig.get_marks().acked_seq == 2);
}

TEST_CASE("sync.new_pairing_drops_the_old_cycle") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.revoke();
  rig.server.reply_delay_ms = 5'000;
  rig.log_set();
  REQUIRE(rig.advance_until([&] { return rig.http.count("POST /api/v1/sync") == 1; }, 30'000));  // its 401 waits
  rig.service->set_link_up(false);  // no new cycle after the pairing: only the old one's reply could come
  rig.server.reply_delay_ms = 100;
  rig.server.pairing_code = "123456";
  std::optional<PairResult> result;
  rig.service->pair("123456", [&result](PairResult answer) { result = answer; });
  rig.advance(10'000);
  REQUIRE(result.has_value());
  CHECK(*result == PairResult::paired);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::paired);
  CHECK_FALSE(status.is_rejected);
  CHECK_FALSE(rig.has_log("sync: token refused"));
}

TEST_CASE("sync.late_pair_reply_is_dropped") {
  SyncRig rig;
  rig.set_address();
  rig.link_up();
  rig.server.reply_delay_ms = 70'000;
  std::vector<PairResult> results;
  rig.service->pair(sync_test::kCode, [&results](PairResult answer) { results.push_back(answer); });
  rig.advance(60'000);
  CHECK(results == std::vector<PairResult>{PairResult::no_server});
  rig.advance(15'000);  // the server's 201 came at 70 s
  CHECK(results.size() == 1);
  CHECK_FALSE(rig.store.read_string("token").has_value());
  CHECK(rig.service->get_status().state == SyncState::not_paired);
}

TEST_CASE("sync.server_codes_are_checked_before_they_are_logged") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set_unsent();
  rig.server.fail_next(1, 503);  // "internal": a good code
  rig.advance(29'000);  // before the retry
  CHECK(rig.has_log("sync: unreachable (internal), next in 30 s"));
  CHECK(rig.service->get_status().state == SyncState::offline);
  for (const std::string& line : rig.log_lines) {
    CHECK(line.find('\n') == std::string::npos);
    CHECK(line.find('\r') == std::string::npos);
  }
}

TEST_CASE("sync.failed_marks_write_before_a_push_still_pushes") {
  SyncRig rig;
  rig.pair_and_sync();
  const auto set = rig.log_set_unsent();
  rig.files.set_failing(true);  // the marks can't be written: the sets still leave the failing flash
  rig.advance(30'000);
  CHECK(rig.http.count("POST /api/v1/sync") == 1);
  CHECK(rig.is_on_server(set.id));
  CHECK(rig.has_log("sync: marks not saved: storage_failed"));
  CHECK(rig.service->get_status().waiting_count == 0);
  CHECK(rig.get_marks().acked_seq == 0);  // on flash: the old marks
  rig.files.set_failing(false);
}

TEST_CASE("sync.unreadable_outbox_is_not_called_unreachable") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set_unsent();
  rig.files.set_unreadable(true);
  rig.advance(30'000);
  CHECK(rig.has_log("sync: outbox not read: storage_failed"));
  CHECK_FALSE(rig.has_log("sync: unreachable"));
  CHECK(rig.service->get_status().state == SyncState::offline);
  rig.files.set_unreadable(false);
}

TEST_CASE("sync.web_hide_of_a_logged_set_is_pulled") {
  SyncRig rig;
  rig.pair_and_sync();
  const auto logged = rig.log_set();
  rig.sync_now();
  REQUIRE(rig.is_on_server(logged.id));
  // The web app deletes the set: the device's id (its prefix, a counter it made), hidden, a later time.
  session::LoggedSet hidden = logged;
  hidden.is_hidden = true;
  rig.server.add_web_record({.id = logged.id,
                             .kind = journal::RecordKind::set,
                             .changed_at_ms = rig.get_now_ms() + 1'000,
                             .is_hidden = true,
                             .data = session::encode_set_data(hidden)});
  rig.sync_now();
  const auto* set = find_set(rig, logged.id);
  REQUIRE(set != nullptr);
  CHECK(set->is_hidden);
  CHECK_FALSE(rig.has_log("not stored"));
  CHECK(rig.get_marks().pull_cursor == rig.server.get_last_change_no());
}

TEST_CASE("sync.logged_set_is_counted_at_once_and_sent_soon") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.log_set();
  rig.advance(30'000);
  REQUIRE(server_sync::make_status_word(rig.service->get_status()) == "SYNCED");
  rig.log_set_unsent();
  CHECK(server_sync::make_status_word(rig.service->get_status()) == "1 WAITING");
  rig.scheduler.run_due();  // the announcement's job, and the push's start
  REQUIRE_FALSE(rig.announced.empty());
  CHECK(rig.announced.back().waiting_count == 1);
  rig.advance(0);  // at once
  CHECK(server_sync::make_status_word(rig.service->get_status()) == "SYNCED");
  CHECK(rig.count_own_on_server() == 3);
}

TEST_CASE("sync.set_logged_during_a_pull_is_sent_right_after") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.reply_delay_ms = 3'000;
  rig.service->sync_now();
  rig.settle();
  REQUIRE(rig.service->is_pulling());
  rig.log_set();
  rig.advance(3'000);  // the pull ends
  rig.server.reply_delay_ms = 0;
  rig.advance(1'000);
  CHECK(rig.count_own_on_server() == 2);
}

TEST_CASE("sync.revoked_device_with_a_large_outbox_is_not_paired") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.revoke();
  rig.server.unread_body_limit = 4'096;  // the 401 closes the connection under a large upload: no reply arrives
  rig.add_own(50);
  rig.advance(30'000);
  const auto status = rig.service->get_status();
  CHECK(status.state == SyncState::not_paired);
  CHECK(status.is_rejected);
  CHECK(rig.http.count("GET /api/v1/device") == 1);
  CHECK(rig.has_log("sync: token refused: not paired"));
  CHECK(rig.get_marks().acked_seq == 0);
}

TEST_CASE("sync.a_reply_with_the_server_time_hands_it_on_once") {
  SyncRig rig;
  std::vector<int64_t> times;
  rig.service->on_server_time = [&times](int64_t unix_ms, int64_t round_trip_ms, std::optional<int64_t>) {
    CHECK(round_trip_ms == 0);  // the demo server's replies take none
    times.push_back(unix_ms);
  };
  rig.pair_and_sync();
  CHECK(times.empty());  // no header, no call (D3)
  const size_t before = rig.http.requests.size();
  int64_t next_ms = sync_test::kStartMs + 1;
  rig.http.next_server_time_ms = next_ms;
  rig.http.after_reply = [&rig, &next_ms](const std::string&) { rig.http.next_server_time_ms = ++next_ms; };
  rig.log_set_unsent();
  rig.sync_now();
  CHECK(rig.http.requests.size() - before == 2);  // the push and the pull
  CHECK(times == std::vector<int64_t>{sync_test::kStartMs + 1, sync_test::kStartMs + 2});
}

TEST_CASE("sync.only_a_genuine_reply_hands_on_the_time") {
  SyncRig rig;
  int call_count = 0;
  rig.service->on_server_time = [&call_count](int64_t, int64_t, std::optional<int64_t>) { ++call_count; };
  rig.pair_and_sync();
  const std::string db_id = rig.server.get_db_id();
  const auto replace_db_id = [db_id](shared::HttpResponse& reply, const std::string& with) {
    const size_t at = reply.body.find(db_id);
    REQUIRE(at != std::string::npos);
    reply.body.replace(at, db_id.size(), with);
  };
  // The next cycle's first reply is the push's (a set waits) or else the pull's.
  const auto sync_with = [&rig](bool has_set, std::function<void(shared::HttpResponse&)> alter) {
    rig.http.next_server_time_ms = sync_test::kStartMs;
    rig.http.alter_stamped_reply = std::move(alter);
    if (has_set) rig.log_set();
    rig.sync_now();
    CHECK_FALSE(rig.http.next_server_time_ms.has_value());  // a reply carried it
    rig.advance(kHourMs);
  };
  for (const bool has_set : {true, false}) {
    CAPTURE(has_set);
    sync_with(has_set, [](shared::HttpResponse& reply) { reply.status_code = 500; });
    sync_with(has_set, [](shared::HttpResponse& reply) { reply.status_code = 403; });
    sync_with(has_set, [](shared::HttpResponse& reply) { reply.body = "<html>"; });
    CHECK(call_count == 0);
  }
  sync_with(false, {});
  CHECK(call_count == 1);  // a pulled page of the known database
  sync_with(true, [&](shared::HttpResponse& reply) { replace_db_id(reply, std::string(32, 'f')); });
  CHECK(call_count == 1);
}

TEST_CASE("sync.a_pairing_reply_hands_on_the_time_only_with_no_database_known") {
  SyncRig rig;
  int call_count = 0;
  rig.service->on_server_time = [&call_count](int64_t, int64_t, std::optional<int64_t>) { ++call_count; };
  rig.set_address();
  rig.link_up();
  rig.http.next_server_time_ms = sync_test::kStartMs;
  REQUIRE(rig.pair() == PairResult::paired);
  CHECK(call_count == 1);
  rig.advance(3'000);
  rig.http.next_server_time_ms = sync_test::kStartMs;
  rig.server.pairing_code = sync_test::kCode;  // it pairs once
  REQUIRE(rig.pair() == PairResult::paired);  // the database is known now, and a pairing reply names none
  CHECK(call_count == 1);
}

TEST_CASE("sync.a_database_change_under_the_pairing_asks_for_server_proof") {
  SyncRig rig;
  std::vector<bool> calls;
  rig.service->on_server_proof_needed = [&calls](bool is_needed) { calls.push_back(is_needed); };
  rig.pair_and_sync();
  CHECK(calls == std::vector<bool>{false});
  rig.server.restore(rig.server.take_snapshot());  // another db_id
  rig.sync_now();
  rig.advance(3'000);
  CHECK(calls == std::vector<bool>{false, true});

  // pairing with a server of another database: the owner's doing, its database is trusted
  calls.clear();
  rig.server.restore(rig.server.take_snapshot());  // another db_id
  rig.server.pairing_code = sync_test::kCode;
  REQUIRE(rig.pair() == PairResult::paired);
  rig.advance(3'000);
  CHECK(calls == std::vector<bool>{false});
}

TEST_CASE("sync_service.note_server_changes") {
  SyncRig rig;
  rig.pair_and_sync();
  const int64_t cursor = rig.get_marks().pull_cursor;
  const size_t requests = rig.http.requests.size();

  rig.service->note_server_changes(cursor);  // at the cursor, and below: nothing
  rig.service->note_server_changes(cursor - 1);
  rig.advance(3'000);
  CHECK(rig.http.requests.size() == requests);

  rig.add_web(1, 1);
  rig.service->note_server_changes(rig.server.get_last_change_no());
  rig.advance(3'000);
  CHECK(rig.http.requests.size() == requests + 1);
  CHECK(rig.get_marks().pull_cursor == rig.server.get_last_change_no());
}

TEST_CASE("sync_service.note_server_changes_during_a_cycle") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.reply_delay_ms = 500;
  const size_t requests = rig.http.requests.size();

  rig.sync_now();  // its pull is on the way
  const int64_t above = rig.get_marks().pull_cursor + 1;
  rig.service->note_server_changes(above);
  rig.service->note_server_changes(above);  // a flag, not a queue
  CHECK(rig.http.requests.size() == requests + 1);
  rig.advance(10'000);
  CHECK(rig.http.requests.size() == requests + 2);

  // What the running cycle's own pull brings needs no other.
  rig.add_web(1, 1);
  rig.sync_now();
  rig.service->note_server_changes(rig.server.get_last_change_no());
  rig.advance(10'000);
  CHECK(rig.http.requests.size() == requests + 3);
}

TEST_CASE("sync_service.note_server_changes_waits_out_a_backoff") {
  SyncRig rig;
  rig.pair_and_sync();
  rig.server.is_reachable = false;
  rig.sync_now();
  rig.advance(1'000);
  REQUIRE(rig.service->get_status().state == SyncState::offline);
  rig.server.is_reachable = true;
  rig.add_web(1, 3);
  const size_t requests = rig.http.requests.size();
  for (int i = 0; i < 50; ++i) {
    rig.service->note_server_changes(rig.server.get_last_change_no() + i);
    rig.advance(200);
  }
  CHECK(rig.http.requests.size() == requests);
  rig.advance(30'000);  // the scheduled retry
  CHECK(rig.get_marks().pull_cursor == rig.server.get_last_change_no());
  CHECK(rig.service->get_status().state == SyncState::synced);
}

// Shared live state (SL6): a set reaches the server, and from it every other screen, without a wait.
TEST_CASE("sync: an own write pushes at once") {
  SyncRig rig;
  rig.pair_and_sync();
  const uint64_t logged_at = rig.scheduler.get_now_ms();
  const auto set = rig.log_set();  // settles the jobs due now, no time passes
  CHECK(rig.scheduler.get_now_ms() == logged_at);
  CHECK(rig.is_on_server(set.id));
  CHECK(rig.is_on_server(set.session_id));
}

TEST_CASE("sync: an own write during a push goes in the next push, right after") {
  SyncRig rig;
  rig.pair_and_sync();
  std::optional<journal::RecordId> second;
  bool is_first_push = true;
  rig.http.after_reply = [&](const std::string& line) {
    if (!line.starts_with("POST /api/v1/sync") || !is_first_push) return;
    is_first_push = false;
    // Logged while the cycle runs on (its pull): its outbox read was before this write.
    const auto& routine = rig.training->get_state().routines.front();
    rig.training->log_set({.routine_id = routine.id,
                           .variant_index = 0,
                           .exercise_id = routine.entries.front().exercise_id,
                           .weight_g = 9000,
                           .reps = 10},
                          rig.get_record_time(), [&](shared::Result<session::LoggedSet> logged) {
                            REQUIRE(logged.has_value());
                            second = logged->id;
                          });
  };
  const size_t pushes_before = rig.http.count("POST /api/v1/sync");
  const uint64_t logged_at = rig.scheduler.get_now_ms();
  rig.log_set();
  REQUIRE(second.has_value());
  CHECK(rig.is_on_server(*second));
  CHECK(rig.http.count("POST /api/v1/sync") == pushes_before + 2);
  CHECK(rig.http.requests.back().at_ms == logged_at);  // no wait between the two cycles
}

TEST_CASE("sync: the confirmed change number resets on a database change") {
  SyncRig rig;
  std::vector<std::pair<int64_t, bool>> confirmed;
  rig.service->on_confirmed = [&confirmed](int64_t change_no, bool is_outbox_empty) {
    confirmed.emplace_back(change_no, is_outbox_empty);
  };
  const auto before = rig.server.take_snapshot();
  rig.pair_and_sync();
  rig.log_set();
  REQUIRE_FALSE(confirmed.empty());
  CHECK(confirmed.back() == std::pair<int64_t, bool>{rig.server.get_last_change_no(), true});
  CHECK(rig.service->get_confirmed_change_no() == rig.server.get_last_change_no());
  rig.server.restore(before);
  confirmed.clear();
  rig.sync_now();
  REQUIRE(confirmed.size() >= 2);
  CHECK(confirmed.front() == std::pair<int64_t, bool>{0, false});  // the database changed: nothing confirmed
  CHECK(confirmed.back().first == rig.server.get_last_change_no());
}

TEST_CASE("sync: a push is in flight until its reply is handled; it ends after the confirm") {
  SyncRig rig;
  std::vector<std::string> events;
  rig.service->on_confirmed = [&](int64_t, bool) {
    events.emplace_back(rig.service->is_pushing() ? "confirmed while pushing" : "confirmed");
  };
  rig.service->on_push_ended = [&] { events.emplace_back("ended"); };
  rig.pair_and_sync();
  events.clear();
  CHECK_FALSE(rig.service->is_pushing());
  rig.log_set();
  REQUIRE(events.size() >= 2);
  CHECK(events[0] == "confirmed");
  CHECK(events[1] == "ended");
  CHECK_FALSE(rig.service->is_pushing());
}

TEST_CASE("sync: the marks-written hook fires once a pull or push has written the marks, naming the database") {
  SyncRig rig;
  std::vector<std::string> named;
  rig.service->on_marks_written = [&] { named.push_back(rig.service->get_marks().db_id); };
  rig.pair_and_sync();
  REQUIRE_FALSE(named.empty());
  CHECK(named.back() == rig.server.get_db_id());
}
