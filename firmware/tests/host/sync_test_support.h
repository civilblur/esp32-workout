#pragma once
// A device with sync for host tests: the journal in memory, its inline writer, the training store loaded from it, the
// sync store, DemoSyncServer as the server and SyncService over them, all on one FakeScheduler. restart() builds the
// journal, the store and the service again over the same files and sync store, as a reboot does.
#include <doctest/doctest.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "demo/demo_sync_server.h"
#include "demo/memory_journal_files.h"
#include "demo/memory_kv_store.h"
#include "fakes/fake_scheduler.h"
#include "history/service/load_training.h"
#include "history/service/training_store.h"
#include "journal/model/seed_records.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "session/model/session_record.h"
#include "sync/model/server_address.h"
#include "sync/service/sync_service.h"

namespace sync_test {

inline constexpr int64_t kStartMs = 1798106400000;  // DemoSyncServer's server time at the start
inline constexpr char kCode[] = "042917";
inline const server_sync::ServerAddress kAddress{"192.168.8.178", 8787};

inline journal::WriterId make_device_writer() {
  return journal::RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value();
}

// A record id of the web app's: not this device's prefix.
inline journal::RecordId make_web_id(int number) {
  journal::RecordId id;
  id.bytes[0] = 0xee;
  id.bytes[14] = static_cast<uint8_t>(number >> 8);
  id.bytes[15] = static_cast<uint8_t>(number);
  return id;
}

inline journal::Record get_seed_exercise() {
  for (const journal::Record& record : journal::get_seed_records()) {
    if (record.kind == journal::RecordKind::exercise) return record;
  }
  FAIL("no seed exercise");
  return {};
}

// Every request the service handed to the HTTP client, with its time and the number of records its body carries; an
// unreachable one too (the server lists only the requests that arrived). A request dropped unsent is not here.
class RecordingHttpClient final : public shared::HttpClient {
 public:
  struct Sent {
    uint64_t at_ms = 0;
    std::string line;  // "METHOD /path?query"
    size_t record_count = 0;
    shared::HttpPriority priority = shared::HttpPriority::background;
  };

  RecordingHttpClient(shared::HttpClient& inner, const FakeScheduler& scheduler)
      : inner_(inner), scheduler_(scheduler) {}

  void send_request(shared::HttpRequest request,
                    std::function<void(shared::Result<shared::HttpResponse>)> on_reply) override {
    if (request.is_wanted && !request.is_wanted()) return;
    const size_t scheme = request.url.find("://");
    const size_t path = request.url.find('/', scheme == std::string::npos ? 0 : scheme + 3);
    Sent sent{.at_ms = scheduler_.get_now_ms(),
              .line = std::string(request.method == shared::HttpMethod::get ? "GET " : "POST ") +
                      request.url.substr(path),
              .priority = request.priority};
    const std::string_view key = "\"seq\":";
    for (size_t at = request.body.find(key); at != std::string::npos; at = request.body.find(key, at + 1)) {
      ++sent.record_count;
    }
    requests.push_back(sent);
    inner_.send_request(std::move(request), [this, line = sent.line, on_reply = std::move(on_reply)](
                                                shared::Result<shared::HttpResponse> reply) {
      if (reply && next_server_time_ms) {
        reply->server_time_ms = std::exchange(next_server_time_ms, std::nullopt);
        if (alter_stamped_reply) std::exchange(alter_stamped_reply, {})(*reply);
      }
      on_reply(std::move(reply));
      if (after_reply) after_reply(line);
    });
  }

  size_t count(std::string_view prefix) const {
    size_t found = 0;
    for (const Sent& sent : requests) found += sent.line.starts_with(prefix) ? 1 : 0;
    return found;
  }

  std::vector<Sent> requests;
  std::optional<int64_t> next_server_time_ms;  // the next reply's X-Server-Time-Ms, once
  std::function<void(shared::HttpResponse&)> alter_stamped_reply;  // changes that reply too, once
  std::function<void(const std::string& line)> after_reply;  // after the reply went to the service

 private:
  shared::HttpClient& inner_;
  const FakeScheduler& scheduler_;
};

struct SyncRig {
  SyncRig() { build(); }
  ~SyncRig() {
    for (int turn = 0; turn < 10'000 && scheduler.has_due(); ++turn) scheduler.run_due();
  }

  // Runs every job due now, and those they post with no delay. A chain of jobs that never ends fails the test: sync
  // must never spin.
  void settle() {
    for (int turn = 0; turn < 10'000 && scheduler.has_due(); ++turn) scheduler.run_due();
    REQUIRE_FALSE(scheduler.has_due());
  }

  // Moves time forward, settling at each due time on the way.
  void advance(uint64_t ms) {
    const uint64_t target = scheduler.get_now_ms() + ms;
    settle();
    for (;;) {
      const auto next = scheduler.get_next_due_ms();
      if (!next || *next > target) break;
      scheduler.advance_ms(static_cast<uint32_t>(*next - scheduler.get_now_ms()));
      server.server_time_ms = get_now_ms();
      settle();
    }
    scheduler.advance_ms(static_cast<uint32_t>(target - scheduler.get_now_ms()));
    server.server_time_ms = get_now_ms();
    settle();
  }

  // Advances in 100 ms steps until `is_done`, at most max_ms; false when it never was.
  bool advance_until(const std::function<bool()>& is_done, uint64_t max_ms = 120'000) {
    for (uint64_t waited = 0; waited <= max_ms; waited += 100) {
      if (is_done()) return true;
      advance(100);
    }
    return false;
  }

  void build() {
    journal = std::make_unique<journal::Journal>(files, is_read_only);
    writer = std::make_unique<journal::InlineJournalWriter>(*journal, scheduler);
    training = std::make_unique<history::TrainingStore>(*writer);
    REQUIRE(history::load_training(*journal, *training, make_device_writer));
    service = std::make_unique<server_sync::SyncService>(server_sync::SyncPorts{
        .http = http,
        .journal = *writer,
        .training = *training,
        .store = store,
        .scheduler = scheduler,
        .record_time = [this] { return get_record_time(); },
        .device_name = "SIBYL SYSTEM OS",
        .log = [this](std::string_view line) { log_lines.emplace_back(line); }});
    service->on_status_changed = [this] { announced.push_back(service->get_status()); };
    service->start();
    if (is_link_up) service->set_link_up(true);
  }

  // A reboot: the jobs already due run (as the journal task's answers would), then all is built again.
  void restart() {
    settle();
    service.reset();
    training.reset();
    writer.reset();
    journal.reset();
    build();
  }

  int64_t get_now_ms() const { return kStartMs + static_cast<int64_t>(scheduler.get_now_ms()); }
  journal::RecordTime get_record_time() const { return {get_now_ms(), false}; }

  void set_address() { REQUIRE(service->set_server_address(kAddress)); }
  void link_up() {
    is_link_up = true;
    service->set_link_up(true);
  }

  server_sync::PairResult pair(std::string_view code = kCode) {
    std::optional<server_sync::PairResult> result;
    service->pair(code, [&result](server_sync::PairResult answer) { result = answer; });
    REQUIRE_FALSE(result.has_value());  // never inside the call
    settle();
    REQUIRE(result.has_value());
    return *result;
  }

  // Address, link up, paired, and the first cycle done.
  void pair_and_sync() {
    set_address();
    link_up();
    REQUIRE(pair() == server_sync::PairResult::paired);
    advance(3'000);
    REQUIRE(service->get_status().state == server_sync::SyncState::synced);
  }

  // Paired before this start: the sync store holds the address and a token.
  void pair_before_start() {
    REQUIRE(store.write_string("server", server_sync::to_shown_text(kAddress)));
    REQUIRE(store.write_string("token", server.issue_token()));
    restart();
  }

  void sync_now() {
    service->sync_now();
    settle();
  }

  // A set logged on the device: its session and the set, two own records.
  session::LoggedSet log_set(int32_t weight_g = 8000) {
    const auto& routine = training->get_state().routines.front();
    std::optional<shared::Result<session::LoggedSet>> answer;
    training->log_set({.routine_id = routine.id,
                       .variant_index = 0,
                       .exercise_id = routine.entries.front().exercise_id,
                       .weight_g = weight_g,
                       .reps = 10},
                      get_record_time(), [&answer](shared::Result<session::LoggedSet> result) { answer = result; });
    settle();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
    return **answer;
  }

  // A set logged and on flash, its push not yet run: the job that starts it waits for the next settle (a test sets up a
  // fault first). The push itself goes at once (kOwnWritePushMs).
  session::LoggedSet log_set_unsent(int32_t weight_g = 8000) {
    const auto& routine = training->get_state().routines.front();
    const size_t set_count = training->get_state().sets.size();
    training->log_set({.routine_id = routine.id,
                       .variant_index = 0,
                       .exercise_id = routine.entries.front().exercise_id,
                       .weight_g = weight_g,
                       .reps = 10},
                      get_record_time(), [](shared::Result<session::LoggedSet> result) { REQUIRE(result.has_value()); });
    // Until the set is applied (on_own_write has posted the outbox check, which waits).
    for (int turn = 0; turn < 100 && training->get_state().sets.size() == set_count; ++turn) scheduler.run_due();
    REQUIRE(training->get_state().sets.size() == set_count + 1);
    return training->get_state().sets.back();
  }

  // `count` new exercises saved on the device in one write: own records. Their ids, in seq order.
  std::vector<journal::RecordId> add_own(int count) {
    std::vector<journal::Record> records;
    for (int i = 0; i < count; ++i) {
      journal::Record record = get_seed_exercise();
      record.id = writer->make_record_id();
      record.changed_at_ms = get_now_ms();
      records.push_back(record);
    }
    std::vector<journal::RecordId> ids;
    for (const journal::Record& record : records) ids.push_back(record.id);
    std::optional<shared::Result<void>> answer;
    training->save(std::move(records), [&answer](shared::Result<void> result) { answer = result; });
    settle();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
    return ids;
  }

  // An exercise the web app added.
  journal::Record make_web_exercise(const journal::RecordId& id) const {
    journal::Record record = get_seed_exercise();
    record.id = id;
    record.changed_at_ms = get_now_ms();
    return record;
  }
  void add_web(int first, int count) {
    for (int number = first; number < first + count; ++number) {
      server.add_web_record(make_web_exercise(make_web_id(number)));
    }
  }

  journal::SyncMarks get_marks() const { return writer->get_sync_marks(); }  // as on flash

  // The month files and their sizes.
  std::map<std::string, size_t> get_month_sizes() const {
    std::map<std::string, size_t> sizes;
    for (const std::string& name : files.list_files().value()) {
      if (name.ends_with(".jl")) sizes[name] = files.read_file(name).value().size();
    }
    return sizes;
  }
  std::string read_months() const {
    std::string text;
    for (const auto& [name, size] : get_month_sizes()) text += files.read_file(name).value();
    return text;
  }

  // The server's records of this device's writer.
  size_t count_own_on_server() const {
    size_t count = 0;
    for (const journal::Record& record : server.get_records()) count += record.writer == make_device_writer() ? 1 : 0;
    return count;
  }
  bool is_on_server(const journal::RecordId& id) const {
    for (const journal::Record& record : server.get_records()) {
      if (record.id == id) return true;
    }
    return false;
  }

  bool has_log(std::string_view text) const {
    for (const std::string& line : log_lines) {
      if (line.find(text) != std::string::npos) return true;
    }
    return false;
  }

  FakeScheduler scheduler;
  demo::DemoSyncServer server{scheduler};
  RecordingHttpClient http{server, scheduler};
  demo::MemoryJournalFiles files;
  demo::MemoryKvStore store;
  std::vector<std::string> log_lines;
  std::vector<server_sync::SyncStatus> announced;
  bool is_read_only = false;
  bool is_link_up = false;
  std::unique_ptr<journal::Journal> journal;
  std::unique_ptr<journal::InlineJournalWriter> writer;
  std::unique_ptr<history::TrainingStore> training;
  std::unique_ptr<server_sync::SyncService> service;
};

}  // namespace sync_test
