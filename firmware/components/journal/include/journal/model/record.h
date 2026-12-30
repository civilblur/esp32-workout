#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "journal/model/record_time.h"

namespace journal {

// 128 bits, written as 32 lower-case hex characters.
struct RecordId {
  std::array<uint8_t, 16> bytes{};

  auto operator<=>(const RecordId&) const = default;
  std::string to_hex() const;
  static std::optional<RecordId> parse_hex(std::string_view hex);  // exactly 32 of 0-9 a-f
};

using WriterId = RecordId;

// A record id's counter (its last 8 bytes) stops here, the largest count meta.json holds exactly: it never wraps.
inline constexpr uint64_t kMaxIdCounter = uint64_t{1} << 53;

enum class RecordKind {
  exercise,
  routine,
  rotation,
  settings,
  weight_plate,
  handle,
  session,
  set,
  ha_settings,
  trigger,
  rest_change,
  other
};

std::string_view to_kind_name(RecordKind kind);
RecordKind parse_kind_name(std::string_view name);  // a name this firmware doesn't know is `other`

// One version of one record: the protocol's envelope (protocol/README.md "The record envelope").
struct Record {
  RecordId id;
  RecordKind kind = RecordKind::other;
  std::string kind_name;  // the kind as written; for `other` it is what keeps the line unchanged
  int64_t changed_at_ms = 0;
  bool is_approx = false;
  WriterId writer;
  uint64_t seq = 0;  // 0: none (seed and pulled records)
  bool is_hidden = false;
  std::string data = "{}";  // a JSON object
};

// A record of this device's own, changed now; the journal fills writer and seq.
Record make_own_record(const RecordId& id, RecordKind kind, RecordTime now, bool is_hidden, std::string data);

// The conflict rule (R9): does version `a` replace version `b`? A full tie keeps `b`.
bool is_newer(const Record& a, const Record& b);

// What an append is for: a logged set may use more of a nearly full journal than an edit. `pulled` is another writer's
// records from the server: they keep their writer, have no seq and use the edit reserve.
enum class AppendKind { set, edit, pulled };

// The free space an append must leave behind.
inline constexpr int64_t kSetReserveBytes = 16 * 1024;
inline constexpr int64_t kEditReserveBytes = 64 * 1024;
inline constexpr int32_t kWarnUsedPercent = 80;

enum class JournalState { ok, read_only, unavailable };

struct JournalStatus {
  JournalState state = JournalState::unavailable;
  int64_t used_bytes = 0;
  int64_t total_bytes = 0;
};

}  // namespace journal
