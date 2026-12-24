#pragma once
// What the ROUTINES tab shows (Routines.dc.html), as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "journal/model/record.h"

namespace routines::ui {

struct RoutineRow {
  journal::RecordId id;
  std::string name;
  std::string next_tag;  // "Next: B1" on the suggested routine; else empty
  std::string detail;    // "Full body · variants B1, B2"
  std::string last_done;  // "4 days ago · B2", "Never"
  std::vector<exercises::MuscleGroup> primary, secondary;

  bool operator==(const RoutineRow&) const = default;
};

struct RoutinesView {
  std::vector<std::string> rotation_tags;  // "A1", "B1", "A2", "B2"; empty: no rotation
  int32_t next_tag_index = -1;             // the suggestion's among them
  std::vector<RoutineRow> rows;
  std::function<void(journal::RecordId)> on_row = {};  // empty: the rows take no tap
  std::function<void()> on_add = {};                   // empty: so does ADD ROUTINE
};

}  // namespace routines::ui
