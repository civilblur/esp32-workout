#pragma once
// A stepper over a fixed list of options (Screen off after, DIM AFTER, DIM BY): the option delta places away in the
// list's order, never past either end. A value not in the list counts as the fallback's place.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace display {

template <size_t Count>
int32_t step_option(const std::array<int32_t, Count>& options, int32_t value, int32_t delta, int32_t fallback) {
  auto found = std::ranges::find(options, value);
  if (found == options.end()) found = std::ranges::find(options, fallback);
  const auto index = static_cast<int32_t>(found == options.end() ? 0 : found - options.begin());
  return options[static_cast<size_t>(std::clamp<int32_t>(index + delta, 0, static_cast<int32_t>(Count) - 1))];
}

}  // namespace display
