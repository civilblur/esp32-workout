#pragma once
// The sync rules: what a server reply means for the device, the sizes and the waits. Pure; nothing here logs, so no
// token or pairing code gets out. The never-lose / never-duplicate core of sync (REQUIREMENTS P1, Y3): the ack moves
// only on an `acked` verdict, or past one record on `skip_first`; the pull cursor only after a page's records are on
// flash (PulledChunks::is_done).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "journal/model/record.h"
#include "shared/model/error.h"
#include "shared/port/http_client.h"
#include "sync/model/sync_wire.h"

namespace server_sync {

// Sizes and times.
inline constexpr size_t kPushBatchMax = 50;      // records per push (the server takes up to 100)
inline constexpr int32_t kPullLimit = 100;       // records per pull page
inline constexpr size_t kPulledChunkMax = 25;    // pulled records per journal append
inline constexpr uint32_t kCycleEveryMs = 900'000;
inline constexpr uint32_t kOutboxCheckMs = 30'000;
// After an own write: at once (shared live state, SL6). A write during a cycle goes in one more cycle right after it.
inline constexpr uint32_t kOwnWritePushMs = 0;
inline constexpr uint32_t kLinkUpDelayMs = 2'000;
inline constexpr uint32_t kBusyRetryMs = 1'000;
inline constexpr uint32_t kReplyDeadlineMs = 60'000;
inline constexpr uint32_t kRefusedRetryMs = 900'000;
inline constexpr size_t kPushReplyMaxBytes = 4'096;
inline constexpr size_t kChangesReplyMaxBytes = 1'048'576;
inline constexpr size_t kPairReplyMaxBytes = 4'096;

// The wait before the next try after failure_count failures in a row: 1 → 30 s, 2 → 60 s, 3 → 120 s, 4 → 300 s, 5 and
// more → 900 s. A count below 1 counts as 1.
uint32_t get_retry_delay_ms(int32_t failure_count);

// The wait before the cycle that follows a database id change, after change_count changes in a row with no acked
// push or pulled page between them: the first one resends at once, a server whose id changes on every reply gets
// the retry waits (get_retry_delay_ms(change_count - 1)), never a tight loop.
uint32_t get_db_change_delay_ms(int32_t change_count);

// The record-id counter is written with the sync marks (meta.json `ids`), so an id already sent is not made again
// when its line is damaged. A push must therefore follow a marks write that came after every record of the batch:
// true when the batch's highest seq is above the journal's last seq at the last marks write. (Every id a batch
// carries sits on an own line appended after the id was made, so that seq stands for the counter.)
// last_seq_at_marks_write: JournalWriter::get_last_seq() read in the on_done of a write_sync_marks that succeeded
// (never after a failed one), and 0 at each start (not get_last_seq() at open: the ids in meta.json may be older
// than lines still in the journal).
bool must_write_marks_before_push(uint64_t batch_last_seq, uint64_t last_seq_at_marks_write);

// POST /api/v1/sync's reply, for a batch of batch_size records whose highest seq is batch_last_seq.
enum class PushVerdict {
  acked,         // the server has the batch: the ack moves to acked_seq
  db_changed,    // another database: ack and pull cursor to 0, adopt db_id, resend everything, pull from 0
  resend_first,  // a record fault at first_count: send records [0, first_count) alone first
  skip_first,    // the batch's first record is refused (code): the ack moves past it; it stays in the journal
  unpaired,      // 401: the token is no longer good
  retry,         // try again after get_retry_delay_ms
  refused,       // the server won't take it (code): try again after kRefusedRetryMs
};

struct PushJudgement {
  PushVerdict verdict = PushVerdict::retry;
  uint64_t acked_seq = 0;
  std::string db_id;  // acked: the reply's, or known_db_id when the reply has none; db_changed: the reply's
  size_t first_count = 0;
  // For the log: an error code, "short_ack", "bad_reply", "status <n>". A server's code is kept only when it is 1 to 32
  // of a-z 0-9 _; any other is "unknown_code" (log lines go to flash: no newline or long text from a server).
  std::string code;
};

PushJudgement judge_push(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id,
                         uint64_t batch_last_seq, size_t batch_size);

// GET /api/v1/changes's reply, for a page asked since `since`.
enum class PullVerdict {
  page,        // append page.records (PulledChunks), then move the cursor to page.next
  db_changed,  // as PushVerdict::db_changed
  unpaired,
  shrink,      // the page is too big or doesn't parse: ask again with get_shrunk_limit
  retry,
  refused,
};

struct PullJudgement {
  PullVerdict verdict = PullVerdict::retry;
  ChangesPage page;
  std::string db_id;  // as PushJudgement's
  std::string code;   // as PushJudgement's
};

PullJudgement judge_pull(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id,
                         int64_t since);

// The pull limit after a shrink verdict: half, rounded down. Nothing at 1: the one record there can't be read, so the
// pull is refused instead of asked again forever.
std::optional<int32_t> get_shrunk_limit(int32_t limit);

// POST /api/v1/pair's reply.
enum class PairResult { paired, wrong_code, no_server, failed };

struct PairJudgement {
  PairResult result = PairResult::failed;
  std::string token;  // paired only; never logged
};

PairJudgement judge_pair(const shared::Result<shared::HttpResponse>& reply);

// A pulled page's records, appended to the journal in chunks of at most kPulledChunkMax. The journal refuses a whole
// append for one record it won't take (input_invalid: say an id with this device's prefix and a counter it never
// made); then that chunk goes again one record at a time, that record is skipped and counted, and the page
// still ends, so the pull never stalls on it.
enum class ChunkStep {
  next,          // the chunk is on flash, or its one record the journal won't take was skipped
  split,         // the journal won't take the chunk: its records go again one by one
  retry_busy,    // the journal is busy: the same chunk again after kBusyRetryMs
  retry,         // the write failed: the same chunk again after get_retry_delay_ms
  journal_full,  // no room: stop syncing (SyncState::journal_full)
};

class PulledChunks {
 public:
  explicit PulledChunks(std::vector<journal::Record> records);

  bool is_done() const { return next_index_ >= records_.size(); }
  // The records of the next append; empty when done.
  std::vector<journal::Record> get_chunk() const;
  // The outcome of appending get_chunk(): ok or the append's error.
  ChunkStep on_appended(const shared::Result<void>& result);

  // Skipped, as ChangesPage::skipped_count: not a GLOSSARY "Refused record" (an own record the server refuses), so
  // these never count in SyncStatus::refused_record_count.
  int32_t get_skipped_count() const { return static_cast<int32_t>(skipped_ids_.size()); }
  // The ids of the skipped records: what a log line may name (never their data).
  const std::vector<journal::RecordId>& get_skipped_ids() const { return skipped_ids_; }

 private:
  size_t get_chunk_size() const;

  std::vector<journal::Record> records_;
  size_t next_index_ = 0;
  size_t split_end_ = 0;  // one record at a time while next_index_ < split_end_
  std::vector<journal::RecordId> skipped_ids_;
};

}  // namespace server_sync
