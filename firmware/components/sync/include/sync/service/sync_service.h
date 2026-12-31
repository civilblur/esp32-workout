#pragma once
// Sync on the main loop: pairing, and the sync cycle (push the outbox, then pull the server's changes) on a schedule,
// driving the pure rules of sync/model/sync_rules.h over the HTTP client and the journal writer's jobs. A logged set
// is never lost or sent twice to no effect: the ack moves only on a reply the rules read as acked (or past one
// refused record), the pull cursor only after the page's records are on flash (REQUIREMENTS P1, Y3). Feature doc:
// docs/features/sync.md.
//
// Never logs a token, a pairing code or a response body. Every reply and job is guarded by a weak alive token, and a
// reply also by its attempt number: a late reply, one from before an unpair, an address change or a new pairing, is
// dropped. on_status_changed and pair's on_done always run from a posted job, never inside the call that caused them.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "history/service/training_store.h"
#include "journal/model/record_time.h"
#include "journal/model/sync_marks.h"
#include "journal/port/journal_writer.h"
#include "shared/port/http_client.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "sync/model/changes_message.h"
#include "sync/model/server_address.h"
#include "sync/model/sync_rules.h"
#include "sync/model/sync_status.h"

namespace server_sync {

struct SyncPorts {
  shared::HttpClient& http;
  journal::JournalWriter& journal;
  history::TrainingStore& training;
  shared::KvStore& store;  // NVS `sync`: `server` (to_shown_text), `token` (64 hex)
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;  // sent_at_ms
  std::string device_name;                           // the /pair name
  std::function<void(std::string_view)> log = {};
};

class SyncService {
 public:
  explicit SyncService(SyncPorts ports);
  SyncService(const SyncService&) = delete;
  SyncService& operator=(const SyncService&) = delete;

  // Reads the store and the marks, and takes training.on_own_write; nothing goes out before set_link_up(true).
  void start();
  void set_link_up(bool is_up);  // up: a cycle after kLinkUpDelayMs
  void sync_now();               // a cycle at once when one may start (ends a backoff)
  // The changes channel's: the server is at change_no. Above the pull cursor → sync_now(), or, during a cycle whose
  // pulls end short of it, one more cycle right after. At or below it, or while a backoff is waited out: nothing (the
  // scheduled retry pulls).
  void note_server_changes(int64_t change_no);
  // The changes channel's, once per connection that stayed open: the server is reachable again, so a backoff after a
  // cycle that couldn't reach it ends with a cycle at once. A refusal's backoff stays.
  void end_offline_backoff();
  // sync_now(), or one more cycle right after the running one: so the server is asked after this call.
  void check_server_now();
  // Where the changes channel connects; nothing while not paired.
  std::optional<ChannelTarget> get_channel_target() const;
  SyncStatus get_status() const { return status_; }
  // The server's pages are coming in: the store changes once per appended chunk until this is false again.
  bool is_pulling() const { return is_pulling_; }
  bool is_pushing() const { return is_pushing_; }  // a push's reply is not handled yet
  std::optional<ServerAddress> get_server_address() const { return address_; }
  // A different address forgets the token (a token is one server's); the same one changes nothing.
  shared::Result<void> set_server_address(const ServerAddress& address);
  void pair(std::string_view code, std::function<void(PairResult)> on_done);  // no address: failed
  shared::Result<void> unpair();  // forgets the token; the journal and its marks stay

  std::function<void()> on_status_changed;
  // true: just paired; false: the token is forgotten (unpair, another address) or refused. Inside the call that causes
  // it.
  std::function<void(bool is_paired)> on_pairing_changed;
  // true: the server's database changed under this pairing; false: the owner paired. The app hands it to the clock.
  std::function<void(bool is_needed)> on_server_proof_needed;
  // The server's time (X-Server-Time-Ms) of a genuine reply only, for the clock: an acked push or a pulled page of the
  // known database, or a pairing while none is known. Never an error, a refusal or a reply that doesn't parse.
  // received_uptime_ms: when the reply's headers were read (nullopt: now).
  std::function<void(int64_t unix_ms, int64_t round_trip_ms, std::optional<int64_t> received_uptime_ms)> on_server_time;
  // The confirmed change number (shared live state): after an acked push whose reply names the server's newest change
  // number, that number and whether the outbox is now empty; 0 and false when the server's database changed. A `live`
  // message stamped at or above it holds every write of this device's the server has.
  std::function<void(int64_t change_no, bool is_outbox_empty)> on_confirmed;
  // A push batch's reply handled (after on_confirmed; the next batch may be in flight already), or the cycle ended
  // under it.
  std::function<void()> on_push_ended;
  // The sync marks were written, or kept in memory when the journal can't take them: get_marks() may name a new db_id.
  std::function<void()> on_marks_written;
  int64_t get_confirmed_change_no() const { return confirmed_change_no_; }
  const journal::SyncMarks& get_marks() const { return marks_; }  // this run's: the ack and the database id

 private:
  // One kind of request in flight at a time: its attempt number, shared with the HTTP worker's is_wanted. 0: none.
  struct Attempt {
    std::shared_ptr<std::atomic<uint32_t>> current = std::make_shared<std::atomic<uint32_t>>(0);
    uint32_t last = 0;
  };
  using ReplyHandler = std::function<void(const shared::Result<shared::HttpResponse>&)>;

  void send(Attempt& attempt, shared::HttpRequest request, ReplyHandler on_reply);
  static void end_attempt(Attempt& attempt) { attempt.current->store(0); }
  shared::HttpRequest make_request(shared::HttpMethod method, std::string path, size_t max_bytes) const;

  bool may_start_cycle() const;
  void begin_cycle();
  void stop_cycle();  // ends the running cycle without a verdict: its replies and jobs are dropped
  void schedule_cycle(uint32_t delay_ms, bool is_backoff);
  void cancel_schedule() { ++schedule_number_; }
  void post_outbox_check();
  void check_outbox();
  void on_own_write();  // counted at once, sent kOwnWritePushMs later

  void push();
  void on_outbox(shared::Result<std::vector<journal::Record>> read);
  void post_batch(size_t count);
  void on_push_reply(const shared::Result<shared::HttpResponse>& reply, size_t count);
  // A push the client got no reply to (not one past the deadline: that server is just silent): a revoked token's 401 can be lost under a large body, so a request with none asks.
  void check_paired(std::string code);
  void pull();
  void on_pull_reply(const shared::Result<shared::HttpResponse>& reply);
  void store_chunk();
  void on_chunk_stored(const shared::Result<int32_t>& stored);
  void finish_page();
  // on_server_time, for a reply the sync accepted that names reply_db_id (empty: it names none).
  void hand_on_server_time(const shared::HttpResponse& reply, std::string_view reply_db_id);
  void change_db(const std::string& db_id, std::function<void()> then);
  void write_marks(std::function<void()> then);
  void end_cycle(SyncState state, std::string_view code = {});
  void reject();

  void forget_token();  // in memory: the store's key is the caller's
  void finish_pair(const shared::Result<shared::HttpResponse>& reply, const std::function<void(PairResult)>& on_done);
  void refresh_waiting();
  void announce();
  void post_in_cycle(uint32_t delay_ms, std::function<void()> step);
  template <class F>
  auto in_cycle(F step);
  void log(std::string_view line) const;

  SyncPorts ports_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::optional<ServerAddress> address_;
  std::string token_;  // a secret, never logged
  SyncStatus status_;
  SyncStatus announced_;
  bool is_started_ = false;
  bool is_link_up_ = false;

  // The marks of this run: written to the journal at each change, kept here when a write fails (or the journal is
  // read-only).
  journal::SyncMarks marks_;
  uint64_t last_seq_at_marks_write_ = 0;  // must_write_marks_before_push's: 0 at the start

  // The schedule.
  uint32_t schedule_number_ = 0;  // a scheduled cycle whose number is no longer this one does nothing
  bool is_backing_off_ = false;   // the scheduled cycle is a retry after a failure: the outbox check waits for it
  int32_t failure_count_ = 0;     // cycles in a row that couldn't reach the server
  bool is_past_deadline_ = false;  // the reply being handled is the deadline's, not the client's
  bool has_unsent_write_ = false;    // an own write the running cycle's outbox reads may have missed
  int64_t confirmed_change_no_ = 0;  // 0: none since the start or since the database changed
  int32_t db_change_count_ = 0;   // database changes in a row, with no acked push or pulled page between them
  bool is_just_paired_ = false;   // no push acked and no page pulled since the pairing: its database is the owner's

  // The running cycle.
  bool is_cycle_running_ = false;
  uint32_t cycle_number_ = 0;  // a job of an older cycle does nothing
  bool is_pulling_ = false;
  bool is_pushing_ = false;
  // Asked for during the running cycle, for one more after it.
  int64_t noted_change_no_ = 0;
  bool is_check_wanted_ = false;
  int32_t cycle_db_change_count_ = 0;
  std::vector<journal::Record> batch_;
  int32_t pull_limit_ = kPullLimit;
  std::optional<PulledChunks> chunks_;
  ChangesPage page_;  // the page being stored, without its records (chunks_ has them)
  int32_t page_record_count_ = 0;
  int32_t page_stored_count_ = 0;

  Attempt cycle_attempt_;
  Attempt pair_attempt_;
  std::function<void(PairResult)> pair_done_;
};

}  // namespace server_sync
