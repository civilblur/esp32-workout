#pragma once
// The changes channel's words (protocol/README.md): the message the server sends on GET /api/v1/stream, and where the
// device opens it.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "session/model/live_state.h"

namespace server_sync {

inline constexpr size_t kChangesMessageMaxBytes = 256;  // the server never sends a longer one

struct ChangesMessage {
  int64_t change_no;       // the server's newest change number
  int64_t server_time_ms;  // the server's clock as the message left; the device's clock does not take it
};

// {"type":"changes","change_no":N,"server_time_ms":T}, N >= 0 and T > 0 whole numbers; anything else: nothing.
std::optional<ChangesMessage> parse_changes_message(std::string_view text);

inline constexpr size_t kLiveMessageMaxBytes = 1024;  // the server never sends a longer one

// The live session state (GLOSSARY "Live session state"; protocol/README.md "Changes channel"):
// {"type":"live","db_id","change_no","server_time_ms","session":null|{id, twins, routine_id, variant, started_at_ms,
// ends_at_ms, last_set{id, exercise_id, logged_at_ms}, rest:null|{set_id, ends_at_ms, total_ms},
// next:null|{exercise_id, set_no}}}. Ids are 32 hex, numbers whole within +-2^53, at most kMaxTwins twins; anything
// else, or over kLiveMessageMaxBytes: nothing.
std::optional<session::LiveState> parse_live_message(std::string_view text);

struct ChannelTarget {
  std::string url;    // ws://<server address>/api/v1/stream
  std::string token;  // the device token: a secret, never logged
};

}  // namespace server_sync
