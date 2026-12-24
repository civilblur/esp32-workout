#pragma once
// What a view hands a drawn widget (ui_kit/widgets.h), as plain data: no LVGL and no roles.h, so view headers and the
// host-built copy functions can include it.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ui_kit {

// One day of the heat map (GLOSSARY "Heat map"): no training, trained in an earlier week, trained this week, or a day
// that has not come yet (blank).
enum class HeatCell : uint8_t { empty, past, current, future };

struct HeatColumn {
  std::array<HeatCell, 7> cells{};  // a week, Monday first
  bool is_fulfilled = false;        // GLOSSARY "Fulfilled week": the accent line under it
};

struct HeatGroup {
  std::string label;  // the month, above its first week
  std::vector<HeatColumn> columns;
};

struct HeatMapSpec {
  std::vector<HeatGroup> groups;
  std::array<std::string, 7> row_labels;  // left of the rows, Monday first; empty: none
};

// One progress mark (a set of an exercise): logged, the one up next, or still to do.
enum class MarkTone { done, next, open };

// One weight chip on a side of the dumbbell drawing.
struct DumbbellChip {
  int32_t weight_g = 0;
  std::string label;
  bool is_missing = false;  // not enough of them are owned: dashed, in warn
};

// One dumbbell from the side (GLOSSARY "Dumbbell view").
struct DumbbellSpec {
  int32_t handle_g = 0;
  std::string handle_label;        // under the grip
  std::vector<DumbbellChip> side;  // one side, nearest the grip first; the other side mirrors it
};

}  // namespace ui_kit
