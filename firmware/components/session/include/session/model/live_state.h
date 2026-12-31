#pragma once
// GLOSSARY "Live session state": the running session, its last set, its rest and what comes next, decided from the
// records by rules L1-L7 (docs/superpowers/specs/2026-12-30-shared-live-state-design.md), as the server decides it.
// The server's decision comes in the stream's `live` message (Task 10); offline, the board decides it here. Pure.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "exercises/model/exercise.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"
#include "session/model/session.h"

namespace session {

inline constexpr int64_t kFutureSlackMs = 60'000;  // L1: a set at most this far ahead of now is a candidate
inline constexpr size_t kMaxTwins = 8;             // L1: the most recently started twins kept
// The most variants a session can name (the records rules' 1-9); a higher one reads as none.
inline constexpr int32_t kMaxVariants = 9;

struct LiveState {
  std::string db_id;
  int64_t change_no = 0;
  struct Session {
    journal::RecordId id;                       // the canonical session
    std::vector<journal::RecordId> twins;       // ascending by start, at most kMaxTwins
    std::optional<journal::RecordId> routine_id;
    int32_t variant_index = -1;
    int64_t started_at_ms = 0;
    int64_t ends_at_ms = 0;
    journal::RecordId last_set_id;
    journal::RecordId last_exercise_id;
    int64_t last_logged_at_ms = 0;
    std::optional<journal::RecordId> rest_set_id;  // none: no rest (L3's end is not after the set)
    int64_t rest_ends_at_ms = 0;
    int64_t rest_total_ms = 0;
    std::optional<journal::RecordId> next_exercise_id;  // none: the routine has no open row
    int32_t next_set_no = 0;

    bool operator==(const Session&) const = default;
  };
  std::optional<Session> session;

  bool operator==(const LiveState&) const = default;
};

// The board's records, decoded: `sets` in L2's order (logged_at_ms, then id).
struct DecideInput {
  std::span<const Session> sessions;
  std::span<const LoggedSet> sets;
  std::span<const exercises::Exercise> exercises;
  std::span<const routines::Routine> routines;
  std::function<std::span<const RestChange>(const journal::RecordId& set_id)> find_rest_changes;
  int64_t gap_ms = 0;
};

// L1-L7 at now_ms. `db_id` and `change_no` are left empty: they are the server's.
LiveState decide_live_state(const DecideInput& input, int64_t now_ms);

}  // namespace session
