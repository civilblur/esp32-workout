#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "calendar/date.h"
#include "journal/model/record.h"

namespace session {

// The rest end `+1 MIN` moved (GLOSSARY "Rest end"), the session record's `rest`: it counts only while `set_id` is the
// session's last counted set.
struct RestEnd {
  journal::RecordId set_id;
  int64_t ends_at_ms = 0;

  bool operator==(const RestEnd&) const = default;
};

struct Session {
  journal::RecordId id;
  std::optional<journal::RecordId> routine_id;
  int32_t variant_index = -1;  // 0-based; -1: none. The record's `variant` is 1-based or null.
  int64_t started_at_ms = 0;
  calendar::Date day;  // Stockholm day it started
  bool is_approximate = false;
  bool is_hidden = false;
  int64_t changed_at_ms = 0;  // the record's (R22)
  std::optional<RestEnd> rest{};
  std::string other_keys = "{}";

  bool operator==(const Session&) const = default;
};

// GLOSSARY "Rest change": one `+1 MIN` tap, insert-only. It counts for the rest after `set_id` only.
struct RestChange {
  journal::RecordId id;
  // Information only: `set_id` alone decides which rest it moves; absent on a record that has none.
  std::optional<journal::RecordId> session_id;
  journal::RecordId set_id;
  int32_t add_ms = 0;
  bool is_hidden = false;
  int64_t changed_at_ms = 0;
  std::string other_keys = "{}";

  bool operator==(const RestChange&) const = default;
};

struct LoggedSet {
  journal::RecordId id;
  journal::RecordId session_id;
  journal::RecordId exercise_id;
  int32_t set_number = 1;
  int32_t weight_g = 0;
  int32_t reps = 0;
  int64_t logged_at_ms = 0;
  bool is_approximate = false;
  bool is_hidden = false;
  int64_t changed_at_ms = 0;
  uint64_t seq = 0;
  std::string other_keys = "{}";

  bool operator==(const LoggedSet&) const = default;
};

}  // namespace session
