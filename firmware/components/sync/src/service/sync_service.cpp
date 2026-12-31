// Sync on the main loop: see sync/service/sync_service.h and docs/features/sync.md.
#include "sync/service/sync_service.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

#include "sync/model/sync_wire.h"

namespace server_sync {
namespace {

constexpr std::string_view kServerKey = "server";
constexpr std::string_view kTokenKey = "token";
constexpr std::string_view kPairPath = "/api/v1/pair";
constexpr std::string_view kPushPath = "/api/v1/sync";
constexpr std::string_view kDevicePath = "/api/v1/device";
constexpr std::string_view kStreamPath = "/api/v1/stream";
constexpr size_t kTokenLength = 64;

bool is_token(std::string_view text) {
  return text.size() == kTokenLength &&
         std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string to_text(shared::Error error) { return std::string(shared::to_error_name(error)); }

}  // namespace

SyncService::SyncService(SyncPorts ports) : ports_(std::move(ports)) {}

// ---- Requests ----

shared::HttpRequest SyncService::make_request(shared::HttpMethod method, std::string path, size_t max_bytes) const {
  shared::HttpRequest request;
  request.url = to_base_url(*address_) + path;
  request.method = method;
  request.max_bytes = max_bytes;
  request.priority = shared::HttpPriority::background;
  return request;
}

// The reply is handled once: the first of the reply and the kReplyDeadlineMs job ends the attempt, and the other then
// finds another attempt number (or none) and does nothing. on_reply runs on the HTTP worker: it only posts.
void SyncService::send(Attempt& attempt, shared::HttpRequest request, ReplyHandler on_reply) {
  if (++attempt.last == 0) ++attempt.last;  // 0 means none
  const uint32_t number = attempt.last;
  const auto current = attempt.current;
  current->store(number);
  request.is_wanted = [current, number] { return current->load() == number; };
  const std::weak_ptr<bool> alive = alive_;
  const auto handler = std::make_shared<ReplyHandler>(std::move(on_reply));
  const auto take = [this, alive, current, number, handler](const shared::Result<shared::HttpResponse>& reply,
                                                           bool is_past_deadline) {
    if (alive.expired()) return;
    uint32_t expected = number;
    if (!current->compare_exchange_strong(expected, 0)) return;  // ended: late, or dropped by unpair and the like
    is_past_deadline_ = is_past_deadline;
    (*handler)(reply);
  };
  ports_.scheduler.post_delayed_job(kReplyDeadlineMs, [take] {
    take(std::unexpected(shared::Error::network_unreachable), true);  // no reply in time: as no response
  });
  shared::Scheduler& scheduler = ports_.scheduler;
  ports_.http.send_request(std::move(request), [&scheduler, take](shared::Result<shared::HttpResponse> reply) {
    scheduler.post_job([take, reply = std::move(reply)] { take(reply, false); });
  });
}

// ---- Start, link, address, pairing ----

void SyncService::start() {
  if (const auto text = ports_.store.read_string(kServerKey)) address_ = parse_server_address(*text);
  if (const auto token = ports_.store.read_string(kTokenKey); token && is_token(*token) && address_) token_ = *token;
  marks_ = ports_.journal.get_sync_marks();
  status_.state = token_.empty() ? SyncState::not_paired : SyncState::paired;
  is_started_ = true;
  ports_.training.on_own_write = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) on_own_write();
  };
  refresh_waiting();
  announce();
  post_outbox_check();
}

// Every kOutboxCheckMs for the run.
void SyncService::post_outbox_check() {
  ports_.scheduler.post_delayed_job(kOutboxCheckMs, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    check_outbox();
    post_outbox_check();
  });
}

void SyncService::set_link_up(bool is_up) {
  if (is_up == is_link_up_) return;
  is_link_up_ = is_up;
  if (is_up) {
    schedule_cycle(kLinkUpDelayMs, false);
  } else {
    cancel_schedule();
    is_backing_off_ = false;
  }
}

void SyncService::sync_now() {
  if (is_cycle_running_ || !may_start_cycle()) return;
  begin_cycle();
}

void SyncService::note_server_changes(int64_t change_no) {
  if (change_no <= marks_.pull_cursor) return;
  if (is_cycle_running_) {
    noted_change_no_ = change_no;  // the newest: compared with the cursor when the cycle ends
    return;
  }
  if (is_backing_off_) return;  // the scheduled retry pulls it: notices must not end a backoff
  sync_now();
}

void SyncService::end_offline_backoff() {
  if (is_backing_off_ && status_.state == SyncState::offline) sync_now();
}

void SyncService::check_server_now() {
  if (is_cycle_running_) {
    is_check_wanted_ = true;
    return;
  }
  sync_now();
}

std::optional<ChannelTarget> SyncService::get_channel_target() const {
  if (token_.empty() || !address_ || status_.is_rejected) return std::nullopt;
  return ChannelTarget{"ws://" + to_shown_text(*address_) + std::string(kStreamPath), token_};
}

// Token first: a failed erase changes nothing. A failed `server` write after it leaves the device unpaired at the old
// address (fails closed: an old token never goes with a new address).
shared::Result<void> SyncService::set_server_address(const ServerAddress& address) {
  if (address_ == address) return {};
  if (const auto erased = ports_.store.erase_key(kTokenKey); !erased) return erased;
  forget_token();
  if (const auto written = ports_.store.write_string(kServerKey, to_shown_text(address)); !written) return written;
  address_ = address;
  return {};
}

shared::Result<void> SyncService::unpair() {
  if (const auto erased = ports_.store.erase_key(kTokenKey); !erased) return erased;
  forget_token();
  return {};
}

// A token is one server's and one pairing's: whatever is under way for the old one ends, its replies are dropped.
void SyncService::forget_token() {
  token_.clear();
  stop_cycle();
  cancel_schedule();
  is_backing_off_ = false;
  failure_count_ = 0;
  db_change_count_ = 0;
  if (pair_done_) {
    end_attempt(pair_attempt_);
    ports_.scheduler.post_job([alive = std::weak_ptr<bool>(alive_), done = std::exchange(pair_done_, {})] {
      if (!alive.expired()) done(PairResult::failed);
    });
  }
  status_.state = SyncState::not_paired;
  status_.is_rejected = false;
  announce();
  if (on_pairing_changed) on_pairing_changed(false);
}

void SyncService::pair(std::string_view code, std::function<void(PairResult)> on_done) {
  const std::weak_ptr<bool> alive = alive_;
  if (!address_) {
    ports_.scheduler.post_job([alive, on_done = std::move(on_done)] {
      if (!alive.expired()) on_done(PairResult::failed);
    });
    return;
  }
  if (pair_done_) {  // a newer pairing replaces it
    ports_.scheduler.post_job([alive, done = std::exchange(pair_done_, {})] {
      if (!alive.expired()) done(PairResult::failed);
    });
  }
  pair_done_ = std::move(on_done);
  shared::HttpRequest request = make_request(shared::HttpMethod::post, std::string(kPairPath), kPairReplyMaxBytes);
  request.priority = shared::HttpPriority::interactive;
  request.body = encode_pair_body(code, ports_.device_name);  // holds the code: never logged
  send(pair_attempt_, std::move(request), [this](const shared::Result<shared::HttpResponse>& reply) {
    finish_pair(reply, std::exchange(pair_done_, {}));
  });
}

// Runs from a posted job (the reply's), so on_done does too.
void SyncService::finish_pair(const shared::Result<shared::HttpResponse>& reply,
                              const std::function<void(PairResult)>& on_done) {
  PairJudgement judgement = judge_pair(reply);
  if (judgement.result == PairResult::paired) {
    if (const auto written = ports_.store.write_string(kTokenKey, judgement.token); !written) {
      log("sync: token not saved: " + to_text(written.error()));
      judgement.result = PairResult::failed;
    }
  }
  switch (judgement.result) {
    case PairResult::paired:
      log("sync: paired");
      is_just_paired_ = true;
      if (on_server_proof_needed) on_server_proof_needed(false);
      hand_on_server_time(*reply, {});  // taken only while no database is known: a pairing reply names none
      stop_cycle();  // a reply for the old token must never reach the new pairing
      token_ = std::move(judgement.token);
      status_.state = SyncState::paired;
      status_.is_rejected = false;
      failure_count_ = 0;
      db_change_count_ = 0;
      announce();
      if (on_pairing_changed) on_pairing_changed(true);
      sync_now();
      break;
    case PairResult::wrong_code:
      log("sync: pairing refused");
      break;
    case PairResult::no_server:
      log("sync: no server");
      break;
    case PairResult::failed:
      log("sync: pairing failed");
      break;
  }
  if (on_done) on_done(judgement.result);
}

// ---- The schedule ----

bool SyncService::may_start_cycle() const {
  return is_started_ && !token_.empty() && address_ && !status_.is_rejected && is_link_up_ &&
         ports_.journal.get_status().state != journal::JournalState::unavailable;
}

void SyncService::schedule_cycle(uint32_t delay_ms, bool is_backoff) {
  const uint32_t number = ++schedule_number_;
  is_backing_off_ = is_backoff;
  ports_.scheduler.post_delayed_job(delay_ms, [this, alive = std::weak_ptr<bool>(alive_), number] {
    if (alive.expired() || number != schedule_number_) return;
    is_backing_off_ = false;
    sync_now();
  });
}

void SyncService::check_outbox() {
  refresh_waiting();
  announce();
  if (status_.waiting_count > 0 && !is_cycle_running_ && !is_backing_off_) sync_now();
}

// The count is read from the writer's cached values, which the write's job brought. A backoff is waited out.
void SyncService::on_own_write() {
  has_unsent_write_ = true;
  refresh_waiting();
  announce();
  ports_.scheduler.post_delayed_job(kOwnWritePushMs, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) check_outbox();
  });
}

// The cycle relies on the journal writer and the store answering every job (their contract): a job that never
// answered would leave is_cycle_running_ set and sync stopped for the run.
void SyncService::begin_cycle() {
  cancel_schedule();
  is_backing_off_ = false;
  is_cycle_running_ = true;
  ++cycle_number_;
  cycle_db_change_count_ = 0;
  noted_change_no_ = 0;
  is_check_wanted_ = false;
  pull_limit_ = kPullLimit;
  batch_.clear();
  chunks_.reset();
  push();
}

void SyncService::stop_cycle() {
  is_cycle_running_ = false;
  is_pulling_ = false;
  if (std::exchange(is_pushing_, false) && on_push_ended) on_push_ended();
  ++cycle_number_;
  end_attempt(cycle_attempt_);
  batch_.clear();
  chunks_.reset();
}

// A step of the running cycle: nothing once the service is gone or the cycle ended.
template <class F>
auto SyncService::in_cycle(F step) {
  return [this, alive = std::weak_ptr<bool>(alive_), number = cycle_number_, step = std::move(step)](
             auto&&... args) mutable {
    if (alive.expired() || number != cycle_number_ || !is_cycle_running_) return;
    step(std::forward<decltype(args)>(args)...);
  };
}

void SyncService::post_in_cycle(uint32_t delay_ms, std::function<void()> step) {
  ports_.scheduler.post_delayed_job(delay_ms, in_cycle([step = std::move(step)] { step(); }));
}

// ---- Push ----

void SyncService::push() {
  is_pulling_ = false;  // also a full resend after a pull found another database
  has_unsent_write_ = false;
  ports_.journal.read_outbox(marks_.acked_seq, kPushBatchMax,
                             in_cycle([this](shared::Result<std::vector<journal::Record>> read) {
                               on_outbox(std::move(read));
                             }));
}

void SyncService::on_outbox(shared::Result<std::vector<journal::Record>> read) {
  if (!read) {
    if (read.error() == shared::Error::busy) {
      post_in_cycle(kBusyRetryMs, [this] { push(); });
      return;
    }
    log("sync: outbox not read: " + to_text(read.error()));  // nothing moves: the same records go next time
    end_cycle(SyncState::offline);  // a local fault: not "unreachable"
    return;
  }
  if (read->empty()) {
    pull();
    return;
  }
  batch_ = std::move(*read);
  // The record-id counter goes to flash with the marks before records carrying its ids leave (sync_rules.h). A
  // read-only journal makes no ids.
  const bool is_writable = ports_.journal.get_status().state == journal::JournalState::ok;
  if (is_writable && must_write_marks_before_push(batch_.back().seq, last_seq_at_marks_write_)) {
    write_marks([this] { post_batch(batch_.size()); });
    return;
  }
  post_batch(batch_.size());
}

void SyncService::post_batch(size_t count) {
  shared::HttpRequest request = make_request(shared::HttpMethod::post, std::string(kPushPath), kPushReplyMaxBytes);
  request.bearer_token = token_;
  request.body = encode_push_body(ports_.journal.get_writer(), ports_.record_time().unix_ms,
                                  std::span<const journal::Record>(batch_.data(), count));
  is_pushing_ = true;
  send(cycle_attempt_, std::move(request),
       in_cycle([this, count](const shared::Result<shared::HttpResponse>& reply) {
         is_pushing_ = false;
         on_push_reply(reply, count);
         // Also when the next batch went out meanwhile: a live message that came before it cannot hold its records.
         if (on_push_ended) on_push_ended();
       }));
}

void SyncService::on_push_reply(const shared::Result<shared::HttpResponse>& reply, size_t count) {
  const PushJudgement judgement = judge_push(reply, marks_.db_id, batch_[count - 1].seq, count);
  switch (judgement.verdict) {
    case PushVerdict::acked: {
      is_just_paired_ = false;
      const auto counts = parse_push_reply(reply->body);
      if (counts) {
        hand_on_server_time(*reply, counts->db_id);
        log("sync: pushed " + std::to_string(count) + ", acked " + std::to_string(judgement.acked_seq) + ", stored " +
            std::to_string(counts->stored) + ", kept " + std::to_string(counts->kept));
        if (counts->future > 0) log("sync: " + std::to_string(counts->future) + " ahead of the server's clock");
      }
      marks_.acked_seq = judgement.acked_seq;
      marks_.db_id = judgement.db_id;
      db_change_count_ = 0;
      refresh_waiting();
      if (counts && counts->change_no) {
        confirmed_change_no_ = *counts->change_no;
        if (on_confirmed) on_confirmed(confirmed_change_no_, status_.waiting_count == 0);
      }
      write_marks([this] { push(); });
      return;
    }
    case PushVerdict::resend_first:
      post_batch(judgement.first_count);
      return;
    case PushVerdict::skip_first: {
      const uint64_t seq = batch_.front().seq;
      log("sync: record " + std::to_string(seq) + " refused: " + judgement.code);
      ++status_.refused_record_count;
      marks_.acked_seq = seq;
      refresh_waiting();
      write_marks([this] { push(); });
      return;
    }
    case PushVerdict::db_changed:
      change_db(judgement.db_id, [this] { push(); });
      return;
    case PushVerdict::unpaired:
      reject();
      return;
    case PushVerdict::retry:
      if (!reply && !is_past_deadline_) {
        check_paired(judgement.code);
        return;
      }
      end_cycle(SyncState::offline, judgement.code);
      return;
    case PushVerdict::refused:
      end_cycle(SyncState::refused, judgement.code);
      return;
  }
}

void SyncService::check_paired(std::string code) {
  shared::HttpRequest request = make_request(shared::HttpMethod::get, std::string(kDevicePath), kPushReplyMaxBytes);
  request.bearer_token = token_;
  send(cycle_attempt_, std::move(request),
       in_cycle([this, code = std::move(code)](const shared::Result<shared::HttpResponse>& reply) {
         if (reply && reply->status_code == 401) {
           reject();
           return;
         }
         end_cycle(SyncState::offline, code);  // the push's error: it is what failed
       }));
}

// ---- Pull ----

void SyncService::pull() {
  // A read-only journal can't take pulled records: it only sends, so the cycle ends as paired, never SYNCED.
  if (ports_.journal.get_status().state != journal::JournalState::ok) {
    end_cycle(SyncState::paired);
    return;
  }
  is_pulling_ = true;
  const std::string path = make_changes_path(marks_.pull_cursor, pull_limit_, ports_.journal.get_writer());
  shared::HttpRequest request = make_request(shared::HttpMethod::get, path, kChangesReplyMaxBytes);
  request.bearer_token = token_;
  send(cycle_attempt_, std::move(request),
       in_cycle([this](const shared::Result<shared::HttpResponse>& reply) { on_pull_reply(reply); }));
}

void SyncService::on_pull_reply(const shared::Result<shared::HttpResponse>& reply) {
  PullJudgement judgement = judge_pull(reply, marks_.db_id, marks_.pull_cursor);
  switch (judgement.verdict) {
    case PullVerdict::page:
      is_just_paired_ = false;
      hand_on_server_time(*reply, judgement.page.db_id);
      db_change_count_ = 0;
      pull_limit_ = kPullLimit;
      page_record_count_ = static_cast<int32_t>(judgement.page.records.size());
      page_stored_count_ = 0;
      if (judgement.page.skipped_count > 0) {
        log("sync: " + std::to_string(judgement.page.skipped_count) + " pulled records not read");
      }
      chunks_.emplace(std::move(judgement.page.records));
      page_ = std::move(judgement.page);
      page_.db_id = judgement.db_id;
      store_chunk();
      return;
    case PullVerdict::db_changed:
      change_db(judgement.db_id, [this] { push(); });
      return;
    case PullVerdict::shrink:
      if (const auto limit = get_shrunk_limit(pull_limit_)) {
        pull_limit_ = *limit;
        pull();
      } else {
        end_cycle(SyncState::refused, judgement.code);
      }
      return;
    case PullVerdict::unpaired:
      reject();
      return;
    case PullVerdict::retry:
      end_cycle(SyncState::offline, judgement.code);
      return;
    case PullVerdict::refused:
      end_cycle(SyncState::refused, judgement.code);
      return;
  }
}

void SyncService::store_chunk() {
  if (chunks_->is_done()) {
    finish_page();
    return;
  }
  // Busy, and a chunk with nothing newer, are answered at once, inside this call: the handler then posts, or goes on
  // to the next chunk (at most a page's records deep).
  ports_.training.store_pulled(chunks_->get_chunk(),
                               in_cycle([this](shared::Result<int32_t> stored) { on_chunk_stored(stored); }));
}

void SyncService::on_chunk_stored(const shared::Result<int32_t>& stored) {
  if (!stored && stored.error() == shared::Error::unsupported) {  // the journal became read-only meanwhile
    end_cycle(SyncState::paired);
    return;
  }
  if (stored) page_stored_count_ += *stored;
  const ChunkStep step = chunks_->on_appended(stored.transform([](int32_t) {}));
  switch (step) {
    case ChunkStep::next:
    case ChunkStep::split:
      store_chunk();
      return;
    case ChunkStep::retry_busy:
      post_in_cycle(kBusyRetryMs, [this] { store_chunk(); });
      return;
    case ChunkStep::retry:
      log("sync: pulled records not stored: " + to_text(stored.error()));
      end_cycle(SyncState::offline);  // a local fault: not "unreachable"
      return;
    case ChunkStep::journal_full:
      log("sync: journal full: pulled records not stored");
      end_cycle(SyncState::journal_full);
      return;
  }
}

// The page's records are on flash (or skipped): only now the cursor moves.
void SyncService::finish_page() {
  for (const journal::RecordId& id : chunks_->get_skipped_ids()) {
    log("sync: pulled record " + id.to_hex() + " not stored");  // the id only, never the data
  }
  log("sync: pulled " + std::to_string(page_record_count_) + ", stored " + std::to_string(page_stored_count_) +
      ", cursor " + std::to_string(page_.next));
  chunks_.reset();
  marks_.pull_cursor = page_.next;
  marks_.db_id = page_.db_id;  // a device that has never pushed learns the id here, so it notices a restore too
  const bool has_more = page_.more;
  write_marks([this, has_more] {
    if (has_more) {
      pull();
    } else {
      end_cycle(SyncState::synced);
    }
  });
}

// ---- Both ----

void SyncService::hand_on_server_time(const shared::HttpResponse& reply, std::string_view reply_db_id) {
  if (!marks_.db_id.empty() && reply_db_id != marks_.db_id) return;
  if (reply.server_time_ms && on_server_time) {
    on_server_time(*reply.server_time_ms, reply.round_trip_ms, reply.received_uptime_ms);
  }
}

void SyncService::change_db(const std::string& db_id, std::function<void()> then) {
  ++db_change_count_;
  // Not after a pairing: a database that changes under it may be another server at this address.
  if (!std::exchange(is_just_paired_, false) && on_server_proof_needed) on_server_proof_needed(true);
  // Two servers answering at one address would otherwise resend the whole journal in a loop.
  if (++cycle_db_change_count_ >= 2) {
    end_cycle(SyncState::refused, "db_id_unstable");
    return;
  }
  log("sync: server database changed: sending everything again");
  marks_ = {.acked_seq = 0, .db_id = db_id, .pull_cursor = 0};
  refresh_waiting();
  confirmed_change_no_ = 0;
  if (on_confirmed) on_confirmed(0, false);
  const uint32_t delay_ms = get_db_change_delay_ms(db_change_count_);
  write_marks([this, delay_ms, then = std::move(then)] { post_in_cycle(delay_ms, then); });
}

// A failed write keeps the marks in memory for the run (the journal keeps its old ones); the cycle goes on. A
// read-only journal writes nothing.
void SyncService::write_marks(std::function<void()> then) {
  if (ports_.journal.get_status().state != journal::JournalState::ok) {
    if (on_marks_written) on_marks_written();
    then();
    return;
  }
  ports_.journal.write_sync_marks(
      marks_, [this, alive = std::weak_ptr<bool>(alive_), number = cycle_number_,
               then = std::move(then)](shared::Result<void> written) {
        if (alive.expired()) return;
        if (written) {
          last_seq_at_marks_write_ = ports_.journal.get_last_seq();  // read in the on_done, as the rule asks
        } else {
          log("sync: marks not saved: " + to_text(written.error()));
        }
        if (on_marks_written) on_marks_written();
        if (number == cycle_number_ && is_cycle_running_) then();
      });
}

void SyncService::reject() {
  log("sync: token refused: not paired");
  stop_cycle();
  cancel_schedule();
  is_backing_off_ = false;
  status_.state = SyncState::not_paired;
  status_.is_rejected = true;  // the token stays until a new pairing
  refresh_waiting();
  announce();
  if (on_pairing_changed) on_pairing_changed(false);
}

void SyncService::end_cycle(SyncState state, std::string_view code) {
  stop_cycle();
  status_.state = state;
  // A check asked for during this cycle gets its own right after, also where this one ended short: it may be the
  // channel's after a 4401. Never noted_change_no_ there: a cursor that can't move would loop.
  const uint32_t next_ms = is_check_wanted_ ? 0 : kCycleEveryMs;
  switch (state) {
    case SyncState::synced: {
      failure_count_ = 0;
      const journal::RecordTime now = ports_.record_time();
      if (!now.is_approximate) status_.synced_at_unix_s = now.unix_ms / 1000;
      if (is_check_wanted_ || noted_change_no_ > marks_.pull_cursor) {
        schedule_cycle(0, false);
      } else {
        schedule_cycle(has_unsent_write_ ? kOwnWritePushMs : kCycleEveryMs, false);
      }
      break;
    }
    case SyncState::offline: {
      ++failure_count_;
      const uint32_t delay_ms = get_retry_delay_ms(failure_count_);
      const std::string next = "next in " + std::to_string(delay_ms / 1000) + " s";
      // code: an error name, our own word or a server code judge_* checked (a-z 0-9 _); empty: a local fault.
      log(code.empty() ? "sync: " + next : "sync: unreachable (" + std::string(code) + "), " + next);
      schedule_cycle(delay_ms, true);
      break;
    }
    case SyncState::refused:
      failure_count_ = 0;
      log("sync: refused (" + std::string(code) + ")");
      schedule_cycle(is_check_wanted_ ? 0 : kRefusedRetryMs, !is_check_wanted_);
      break;
    case SyncState::journal_full:
      // The push still works: a logged set goes at the next outbox check; the pull is tried again each cycle.
      failure_count_ = 0;
      schedule_cycle(next_ms, false);
      break;
    case SyncState::paired:  // a read-only journal: sent, not pulled
      failure_count_ = 0;
      schedule_cycle(next_ms, false);
      break;
    case SyncState::not_paired:
      break;
  }
  refresh_waiting();
  announce();
}

// ---- Status ----

void SyncService::refresh_waiting() {
  const uint64_t last_seq = ports_.journal.get_last_seq();
  status_.waiting_count = last_seq > marks_.acked_seq ? last_seq - marks_.acked_seq : 0;
}

void SyncService::announce() {
  if (status_ == announced_) return;
  announced_ = status_;
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired() && on_status_changed) on_status_changed();
  });
}

void SyncService::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

}  // namespace server_sync
