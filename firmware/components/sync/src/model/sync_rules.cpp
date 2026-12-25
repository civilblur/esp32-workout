// The sync rules: see sync/model/sync_rules.h.
#include "sync/model/sync_rules.h"

#include <algorithm>
#include <array>
#include <utility>

namespace server_sync {
namespace {

bool is_success(int32_t status) { return status >= 200 && status < 300; }

bool is_retryable(int32_t status) { return status == 429 || status >= 500; }

constexpr size_t kMaxCodeLength = 32;

// A code from the server as the log may hold it: 1 to 32 of a-z 0-9 _, else unknown_code. Log lines go to flash (the
// logbook); a server's newline or long text must never forge or flood them.
std::string to_log_code(std::string_view code) {
  const auto is_code_char = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; };
  const bool is_code = !code.empty() && code.size() <= kMaxCodeLength && std::ranges::all_of(code, is_code_char);
  return is_code ? std::string(code) : std::string("unknown_code");
}

// The error code of a body, or "status <n>" when it has none.
std::string get_error_code(const shared::HttpResponse& response) {
  const auto error = parse_api_error(response.body);
  if (error) return to_log_code(error->error);
  return "status " + std::to_string(response.status_code);
}

// Both known: a server that says another database than the one the device synced with.
bool is_other_db(std::string_view reply_db_id, std::string_view known_db_id) {
  return !reply_db_id.empty() && !known_db_id.empty() && reply_db_id != known_db_id;
}

std::string pick_db_id(std::string_view reply_db_id, std::string_view known_db_id) {
  return std::string(reply_db_id.empty() ? known_db_id : reply_db_id);
}

PushJudgement make_push(PushVerdict verdict, std::string code = {}) {
  PushJudgement judgement;
  judgement.verdict = verdict;
  judgement.code = std::move(code);
  return judgement;
}

PullJudgement make_pull(PullVerdict verdict, std::string code = {}) {
  PullJudgement judgement;
  judgement.verdict = verdict;
  judgement.code = std::move(code);
  return judgement;
}

PushJudgement judge_push_success(const shared::HttpResponse& response, std::string_view known_db_id,
                                 uint64_t batch_last_seq) {
  const auto reply = parse_push_reply(response.body);
  if (!reply) return make_push(PushVerdict::retry, "bad_reply");
  if (is_other_db(reply->db_id, known_db_id)) {
    PushJudgement judgement = make_push(PushVerdict::db_changed);
    judgement.db_id = reply->db_id;
    return judgement;
  }
  // The Contract acks the batch's highest seq; acking less would send the same batch again in a tight loop.
  if (reply->acked_seq < batch_last_seq) return make_push(PushVerdict::retry, "short_ack");
  PushJudgement judgement = make_push(PushVerdict::acked);
  judgement.acked_seq = batch_last_seq;  // never past what was sent
  judgement.db_id = pick_db_id(reply->db_id, known_db_id);
  return judgement;
}

PushJudgement judge_push_record_fault(const ApiErrorBody& error, size_t batch_size) {
  if (error.index && *error.index == 0) return make_push(PushVerdict::skip_first, to_log_code(error.detail));
  if (error.index && *error.index > 0 && static_cast<size_t>(*error.index) < batch_size) {
    PushJudgement judgement = make_push(PushVerdict::resend_first, to_log_code(error.detail));
    judgement.first_count = static_cast<size_t>(*error.index);
    return judgement;
  }
  return make_push(PushVerdict::refused, to_log_code(error.error));
}

PullJudgement judge_pull_success(const shared::HttpResponse& response, std::string_view known_db_id, int64_t since) {
  // One record the device can't parse (data nested past cJSON's limit) is cut down to a page of 1 and then refused,
  // instead of retried forever.
  auto page = parse_changes_reply(response.body);
  if (!page) return make_pull(PullVerdict::shrink, "bad_reply");
  if (is_other_db(page->db_id, known_db_id)) {
    PullJudgement judgement = make_pull(PullVerdict::db_changed);
    judgement.db_id = page->db_id;
    return judgement;
  }
  // Either would pull the same page forever.
  if (page->next < since || (page->more && page->next == since)) return make_pull(PullVerdict::refused, "bad_next");
  PullJudgement judgement = make_pull(PullVerdict::page);
  judgement.db_id = pick_db_id(page->db_id, known_db_id);
  judgement.page = std::move(*page);
  return judgement;
}

}  // namespace

uint32_t get_retry_delay_ms(int32_t failure_count) {
  static constexpr std::array<uint32_t, 5> kDelaysMs = {30'000, 60'000, 120'000, 300'000, 900'000};
  const int32_t index = std::clamp<int32_t>(failure_count, 1, static_cast<int32_t>(kDelaysMs.size())) - 1;
  return kDelaysMs[static_cast<size_t>(index)];
}

uint32_t get_db_change_delay_ms(int32_t change_count) {
  if (change_count <= 1) return 0;
  return get_retry_delay_ms(change_count - 1);
}

bool must_write_marks_before_push(uint64_t batch_last_seq, uint64_t last_seq_at_marks_write) {
  return batch_last_seq > last_seq_at_marks_write;
}

PushJudgement judge_push(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id,
                         uint64_t batch_last_seq, size_t batch_size) {
  if (!reply) return make_push(PushVerdict::retry, std::string(shared::to_error_name(reply.error())));
  const shared::HttpResponse& response = *reply;
  if (response.status_code == 401) return make_push(PushVerdict::unpaired, "unauthorized");
  if (is_success(response.status_code)) return judge_push_success(response, known_db_id, batch_last_seq);
  if (response.status_code == 422) {
    const auto error = parse_api_error(response.body);
    if (error && error->error == "invalid_record") return judge_push_record_fault(*error, batch_size);
  }
  if (is_retryable(response.status_code)) return make_push(PushVerdict::retry, get_error_code(response));
  return make_push(PushVerdict::refused, get_error_code(response));
}

PullJudgement judge_pull(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id,
                         int64_t since) {
  if (!reply) {
    const shared::Error error = reply.error();
    const PullVerdict verdict = error == shared::Error::too_large ? PullVerdict::shrink : PullVerdict::retry;
    return make_pull(verdict, std::string(shared::to_error_name(error)));
  }
  const shared::HttpResponse& response = *reply;
  if (response.status_code == 401) return make_pull(PullVerdict::unpaired, "unauthorized");
  if (is_success(response.status_code)) return judge_pull_success(response, known_db_id, since);
  if (is_retryable(response.status_code)) return make_pull(PullVerdict::retry, get_error_code(response));
  return make_pull(PullVerdict::refused, get_error_code(response));
}

std::optional<int32_t> get_shrunk_limit(int32_t limit) {
  if (limit <= 1) return std::nullopt;
  return limit / 2;
}

PairJudgement judge_pair(const shared::Result<shared::HttpResponse>& reply) {
  PairJudgement judgement;
  if (!reply) {
    judgement.result = PairResult::no_server;
    return judgement;
  }
  if (is_success(reply->status_code)) {
    auto pair = parse_pair_reply(reply->body);
    if (pair) {
      judgement.result = PairResult::paired;
      judgement.token = std::move(pair->token);
    }
    return judgement;
  }
  if (reply->status_code == 401) judgement.result = PairResult::wrong_code;
  return judgement;
}

PulledChunks::PulledChunks(std::vector<journal::Record> records) : records_(std::move(records)) {}

size_t PulledChunks::get_chunk_size() const {
  if (next_index_ < split_end_) return 1;
  return std::min(kPulledChunkMax, records_.size() - next_index_);
}

std::vector<journal::Record> PulledChunks::get_chunk() const {
  if (is_done()) return {};
  const auto first = records_.begin() + static_cast<std::ptrdiff_t>(next_index_);
  return {first, first + static_cast<std::ptrdiff_t>(get_chunk_size())};
}

ChunkStep PulledChunks::on_appended(const shared::Result<void>& result) {
  if (is_done()) return ChunkStep::next;
  const size_t size = get_chunk_size();
  if (result) {
    next_index_ += size;
    return ChunkStep::next;
  }
  switch (result.error()) {
    case shared::Error::input_invalid:
      if (size > 1) {
        split_end_ = next_index_ + size;
        return ChunkStep::split;
      }
      skipped_ids_.push_back(records_[next_index_].id);
      next_index_ += 1;
      return ChunkStep::next;
    case shared::Error::busy:
      return ChunkStep::retry_busy;
    case shared::Error::storage_full:
      return ChunkStep::journal_full;
    default:
      return ChunkStep::retry;
  }
}

}  // namespace server_sync
