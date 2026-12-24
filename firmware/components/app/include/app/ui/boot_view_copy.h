#pragma once
// The boot screen's words (GLOSSARY "Boot screen"): the boot sequence's state and what the services say, as a
// ui_kit::BootView. No LVGL: the host tests build it.
#include <cstdint>
#include <optional>
#include <string>

#include "app/model/boot_sequence.h"
#include "ui_kit/boot_view.h"

namespace app::ui {

// What the training store says once the clock is known (history::HomeSummary, TrainingSettings).
struct BootReading {
  std::optional<int32_t> days_since_last;  // none without a session yet
  int32_t this_week_count = 0;
  int32_t weekly_target = 0;
  int32_t remind_after_days = 0;
};

struct BootFacts {
  std::string clock_text;    // "07:42" once the clock is known, else empty
  std::string network_name;  // the network being joined or joined, as given; empty when none is known
  int32_t crashes_in_a_row = 0;
  std::optional<BootReading> reading;  // once the CLOCK line is set
};

ui_kit::BootView make_boot_view(const BootState& state, const BootFacts& facts);

}  // namespace app::ui
