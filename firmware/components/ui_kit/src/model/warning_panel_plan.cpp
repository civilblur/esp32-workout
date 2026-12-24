#include "ui_kit/warning_panel_plan.h"

#include <algorithm>

namespace ui_kit {

namespace {
constexpr std::size_t kMaxRows = 1;  // one warning row (owner 2026-12-09)
}

WarningPanelPlan get_warning_panel_plan(std::size_t count, bool has_state) {
  const std::size_t listed = has_state ? 0 : std::min(count, kMaxRows);
  const std::size_t hidden = count - listed;
  // "Visa N till" only beside a listed warning; beside a trip state the warning icon alone.
  return {.listed = listed,
          .hidden = hidden,
          .counts = !has_state && hidden > 0,
          .is_icon_button = has_state && count > 0};
}

}  // namespace ui_kit
