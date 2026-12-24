#pragma once
// What the big countdown's warning row shows for a number of warnings (owner 2026-12-09; it was two rows, 2026-12-07),
// as pure data: the most important one only, its text cut to one row; with more, the button says how many are not
// listed ("Visa 1 till"). Beside the big countdown's trip state no warning is listed: the button is the warning icon
// alone, for any count (orchestrator 2026-12-13: never "Visa N till" with nothing listed; the icon says the button is
// about SL's warnings, not the trip state; "⚠ Visa detaljer" cut the longest late line).
#include <cstddef>

namespace ui_kit {

struct WarningPanelPlan {
  std::size_t listed = 0;   // the warnings with a row: min(count, 1)
  std::size_t hidden = 0;   // the warnings behind the button only: the "Visa X till" number
  bool counts = false;      // the button says "Visa X till"; false: "Visa detaljer"
  bool is_icon_button = false;  // the button is the warning icon alone, no words (beside a trip state)
};

// has_state: the trip state takes the row (WarningPanelContent::state_text).
WarningPanelPlan get_warning_panel_plan(std::size_t count, bool has_state = false);

}  // namespace ui_kit
