// Copied from esp32-music-display components/screen_schedule/src/model/screen_rotation.cpp at 63816ace; changed:
// namespace display; to_rotation_text out (the copy table's make_rotation_text); get_rotation_index and
// read_rotation_deg are new.
#include "display/model/screen_rotation.h"

#include <algorithm>

#include "display/model/display_settings.h"

namespace display {

int32_t make_rotation_deg(int32_t stored_deg) {
  return std::ranges::find(kScreenRotationsDeg, stored_deg) != kScreenRotationsDeg.end() ? stored_deg : 0;
}

int32_t get_rotation_index(int32_t rotation_deg) {
  const auto found = std::ranges::find(kScreenRotationsDeg, rotation_deg);
  return found == kScreenRotationsDeg.end() ? 0 : static_cast<int32_t>(found - kScreenRotationsDeg.begin());
}

int32_t read_rotation_deg(const shared::SettingsStore& settings) {
  return make_rotation_deg(settings.read_setting(kScreenRotationSetting));
}

}  // namespace display
