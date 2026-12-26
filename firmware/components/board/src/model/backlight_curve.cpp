// Copied from esp32-music-display components/board/src/model/backlight_curve.cpp at 63816ace; changed: nothing.
#include "board/model/backlight_curve.h"

#include <algorithm>
#include <cmath>

namespace board {

float to_backlight_power_pct(float level_pct) {
  constexpr float kFullPct = 100.0F;
  const float clamped_pct = std::clamp(level_pct, 0.0F, kFullPct);
  if (clamped_pct <= kBacklightCurveLowestPct) return clamped_pct;
  const float share = (clamped_pct - kBacklightCurveLowestPct) / (kFullPct - kBacklightCurveLowestPct);
  return kBacklightCurveLowestPct + (kFullPct - kBacklightCurveLowestPct) * std::pow(share, kBacklightCurveGamma);
}

}  // namespace board
