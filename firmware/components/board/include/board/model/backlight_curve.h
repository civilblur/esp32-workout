// Copied from esp32-music-display components/board/include/board/model/backlight_curve.h at 63816ace; changed: the owner's line
// names esp32-music-display (the same owner, the same board) and light follow.
#pragma once

// The backlight's level as the eye sees it, turned into the share of power the LED gets. The eye sees light on a
// curve, not in a straight line: at 10 % of the power the screen still looks about a third as bright as at full, so
// low settings looked too bright. A level is mapped with a power curve (kBacklightCurveGamma) between the lowest
// level (kBacklightCurveLowestPct, which keeps the power it had before the curve: very low, still readable in the dark)
// and 100 %, which stays fully on. 0 stays off. Owner (on esp32-music-display), 2026-12-25: a stronger effect for low
// brightness and for RELATIVE BRIGHTNESS (here: light follow).

namespace board {

inline constexpr float kBacklightCurveGamma = 2.2F;
inline constexpr float kBacklightCurveLowestPct = 5.0F;

// level_pct 0…100 (a fraction during a fade) → the LED's power, 0…100. Below kBacklightCurveLowestPct (only during a
// fade from off) the power rises in a straight line from 0.
float to_backlight_power_pct(float level_pct);

}  // namespace board
