#pragma once
// The bodies and paths of the server API (protocol/README.md), as the device sends and reads them. Pure; nothing here
// logs, so no token or pairing code gets out. The namespace is server_sync: POSIX declares a global sync().

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "journal/model/record.h"
#include "shared/model/error.h"

namespace server_sync {

// POST /api/v1/sync.
std::string encode_push_body(const journal::WriterId& writer, int64_t sent_at_ms,
                             std::span<const journal::Record> records);

struct PushReply {
  uint64_t acked_seq = 0;
  int32_t stored = 0;
  int32_t kept = 0;
  int32_t future = 0;
  int64_t server_time_ms = 0;
  std::string db_id;  // empty: a server without one
  std::optional<int64_t> change_no;  // the server's newest change number after the commit; none: an older server
};

// protocol_invalid on bad JSON, a missing, negative or non-whole number, or a db_id the journal's marks can't hold
// (journal::is_db_id).
shared::Result<PushReply> parse_push_reply(std::string_view body);

struct ChangesPage {
  std::vector<journal::Record> records;  // each with seq 0, ready for a pulled append
  int64_t next = 0;
  bool more = false;
  std::string db_id;          // as PushReply's
  int32_t skipped_count = 0;  // records that didn't decode or have the all-zero id
};

// protocol_invalid as parse_push_reply; a bad record is skipped, not an error.
shared::Result<ChangesPage> parse_changes_reply(std::string_view body);

struct ApiErrorBody {
  std::string error;
  std::string detail;
  std::optional<int32_t> index;  // a record fault's
};

// Nothing when the body isn't an object with an "error" string.
std::optional<ApiErrorBody> parse_api_error(std::string_view body);

// POST /api/v1/pair.
std::string encode_pair_body(std::string_view code, std::string_view name);

struct PairReply {
  std::string token;  // 64 lower-case hex; never logged
  int64_t device_id = 0;
};

shared::Result<PairReply> parse_pair_reply(std::string_view body);

// GET /api/v1/changes, path and query.
std::string make_changes_path(int64_t since, int32_t limit, const journal::WriterId& exclude_writer);

}  // namespace server_sync
