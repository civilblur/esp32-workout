#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace journal {

// What the journal keeps for sync (meta.json), written together.
struct SyncMarks {
  uint64_t acked_seq = 0;  // the server has every own record up to this sequence number
  std::string db_id;       // the server's database id; empty: no server seen
  int64_t pull_cursor = 0;  // the server change number pulled up to

  bool operator==(const SyncMarks&) const = default;
};

// 0 to 64 of 0-9 a-f.
bool is_db_id(std::string_view text);

}  // namespace journal
