// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/screen_rotation.h at
// 63816ace; changed: namespace display; the text is the copy table's (display/ui/screen_views.h, make_rotation_text);
// get_rotation_index and read_rotation_deg are new (the SCREEN row's segments, the start before the boot screen).
#pragma once

#include <array>
#include <cstdint>

#include "shared/model/setting.h"

namespace display {

// GLOSSARY "Screen rotation": the four ways the picture can turn, in the order SCREEN's segments list them.
inline constexpr std::array<int32_t, 4> kScreenRotationsDeg = {0, 90, 180, 270};

int32_t make_rotation_deg(int32_t stored_deg);  // one of kScreenRotationsDeg; any other value → 0
int32_t get_rotation_index(int32_t rotation_deg);  // its place in kScreenRotationsDeg; any other value → 0 (0°)
// The stored rotation (kScreenRotationSetting), made one of kScreenRotationsDeg: missing or unreadable reads as 0.
int32_t read_rotation_deg(const shared::SettingsStore& settings);

}  // namespace display
