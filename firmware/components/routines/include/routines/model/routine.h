#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "journal/model/record.h"

namespace routines {

struct RoutineEntry {
  journal::RecordId exercise_id;
  int32_t sets = 3;
  int32_t reps = 10;
  int32_t rest_s = 90;

  bool operator==(const RoutineEntry&) const = default;
};

struct Routine {
  journal::RecordId id;
  std::string name;
  std::string short_name;
  std::string type;  // the stored key ("full_body", …) or any text
  std::string note;
  std::vector<RoutineEntry> entries;
  // The variant block sits before entries[variant_position] (entries.size(): at the end); -1: no block.
  int32_t variant_position = -1;
  std::vector<std::vector<RoutineEntry>> variants;
  bool is_hidden = false;
  std::string other_keys = "{}";

  bool operator==(const Routine&) const = default;
};

struct Rotation {
  journal::RecordId id;  // the one rotation record's (the seed's rotation/main)
  std::vector<journal::RecordId> routine_ids;
  std::string other_keys = "{}";

  bool operator==(const Rotation&) const = default;
};

// "B1" for Routine B's first variant; empty for -1.
std::string get_variant_tag(const Routine& routine, int32_t variant_index);

struct SessionItem {
  RoutineEntry entry;
  bool is_variant = false;
};

// The exercises of one session in list order: the entries, with the variant's at the block's place. A variant_index
// that names no variant gives the entries alone.
std::vector<SessionItem> get_session_items(const Routine& routine, int32_t variant_index);

}  // namespace routines
