// The text check every scenario runs once its screen has settled (sim_main): text that cuts into other text, sits
// too close to it, is cut off, or is out of line with its neighbours fails the scenario.
#pragma once

#include <string_view>

namespace sim {

// Checks the loaded screen (or the alert over it, when one is open). Rules:
//  1. Gap: two texts never overlap; side by side they keep at least ui_kit::kSpace4 between them. Stacked lines may
//     touch box to box (a line's height already holds its leading).
//  2. Fit: a label shows all its text. Ending in "…" (or cut by its box) is allowed only for SL text, marked with
//     ui_kit::kSlTextFlag. A wrapped line never starts with closing punctuation ("。", "，", "）"…).
//  3. Alignment: texts side by side share their vertical centre or their baseline (±1 px); a list's row titles share
//     their left edge and its values before a chevron share their right edge (±1 px).
//  4. Deliberate layout: a row marked ui_kit::kTopAlignedFlag (a card's left column and its countdown) starts all its
//     columns at one top edge, the top of what each shows (±1 px), instead of rule 3's centres; every text in a
//     countdown slot (ui_kit::kCountdownSlotFlag) is centred on the slot (±1 px).
void check_text_layout(std::string_view scenario_name);

}  // namespace sim
