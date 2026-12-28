#pragma once
// What a view hands a drawn widget (ui_kit/widgets.h), as plain data: no LVGL and no roles.h, so view headers and the
// host-built copy functions can include it.
#include <array>
#include <cstdint>
#include <optional>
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
  int32_t max_width = 0;  // > 0: the oldest weeks that don't fit this width (month labels too) are left out
};

// One progress mark (a set of an exercise): logged, the one up next, or still to do.
enum class MarkTone { done, next, open };

// The boxes a code of digits is typed into (GLOSSARY "Code boxes"), length of them.
struct CodeBoxesSpec {
  std::string digits;
  int32_t length = 6;
  bool is_wrong = false;  // the code was refused: every box in warn, no caret
  bool has_caret = true;  // the box after the digits shows where the next one goes
};

// One weight plate on a side of the dumbbell drawing.
struct DumbbellPlate {
  int32_t weight_g = 0;
  std::string label;
  bool is_missing = false;  // not enough of them are owned: dashed, in warn
};

// One dumbbell from the side (GLOSSARY "Dumbbell view").
struct DumbbellSpec {
  int32_t handle_g = 0;
  std::string handle_label;        // the handle bracket's words, under the grip (HANDLE 1.25 KG)
  std::vector<DumbbellPlate> side;  // one side, nearest the grip first; the other side mirrors it
};

// One point of make_point_chart, placed by its day. label: above the point (may be empty). is_marked: filled, in the
// accent.
struct ChartPoint {
  int32_t x_day = 0;
  int32_t y = 0;
  std::string label;
  bool is_marked = false;

  bool operator==(const ChartPoint&) const = default;
};

// A word of an axis, at a y value or a day.
struct ChartAxisLabel {
  int32_t value = 0;
  std::string text;

  bool operator==(const ChartAxisLabel&) const = default;
};

// GLOSSARY "Point chart".
struct PointChartSpec {
  int32_t first_day = 0;  // the chart's left and right ends
  int32_t last_day = 0;
  int32_t y_min = 0;  // the lowest and highest grid line
  int32_t y_max = 0;
  std::vector<ChartPoint> points;  // by day
  std::vector<ChartAxisLabel> y_labels;  // one grid line each
  std::vector<ChartAxisLabel> x_labels;
  bool shows_point_labels = false;

  bool operator==(const PointChartSpec&) const = default;
};

// GLOSSARY "Group bar": parts of the track's width, in thousandths.
struct GroupBarSpec {
  int32_t main_permille = 0;
  int32_t helping_permille = 0;
  int32_t average_permille = 0;
  uint32_t main_rgb = 0;
  uint32_t helping_rgb = 0;

  bool operator==(const GroupBarSpec&) const = default;
};

// The light follow chart (GLOSSARY "Light follow", LightFollow.dc.html): a fixed frame, positions in px from its top
// left. x: the light's level, 0 % at kFollowChartLeftPx to 100 % at kFollowChartRightPx; y: the screen floor at
// kFollowChartFloorYPx up to the screen ceiling at kFollowChartCeilingYPx. The view places the points, the widget draws
// the axes, a dashed upright at the reference max, the line, the dot with its dashed guides and the words.
inline constexpr int32_t kFollowChartWidthPx = 168;
inline constexpr int32_t kFollowChartHeightPx = 88;
inline constexpr int32_t kFollowChartLeftPx = 36;
inline constexpr int32_t kFollowChartRightPx = 164;
inline constexpr int32_t kFollowChartCeilingYPx = 8;
inline constexpr int32_t kFollowChartFloorYPx = 64;

struct FollowChartPoint {
  int32_t x = 0;
  int32_t y = 0;

  bool operator==(const FollowChartPoint&) const = default;
};

struct FollowChartSpec {
  std::vector<FollowChartPoint> line;    // the floor at light 0, the ceiling at the reference max, the ceiling at 100 %
  int32_t max_x = 0;                     // the reference max's dashed upright
  std::optional<FollowChartPoint> dot;   // the readout's two numbers; none: no dot (the light off, or no level yet)
  std::string ceiling_text;              // at the left, beside the line's top and its start
  std::string floor_text;
  std::string zero_text;                 // under the axis at light 0 and at the reference max
  std::string max_text;
  bool shows_x_labels = true;            // false: a line over the panel's bottom takes their place

  bool operator==(const FollowChartSpec&) const = default;
};

}  // namespace ui_kit
