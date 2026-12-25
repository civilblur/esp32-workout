#pragma once
// Where a text is on the screen, for a finger that taps it: the simulator's finger and the device's serial tap-text.
#include <optional>
#include <string_view>

#include "lvgl.h"

namespace app {

// The centre of the first visible label whose text is exactly `text`, on the top layer first, then the active screen
// (a text area's typed text only when no other label has it); else of the key of that text on a visible keyboard
// (ui_kit::make_keyboard) or number pad (ui_kit::make_number_pad). None when there is no such text.
std::optional<lv_point_t> find_label_centre(std::string_view text);

// The centre of the key with that text on a visible keyboard or number pad only (the letter or digit to type), else
// none.
std::optional<lv_point_t> find_key_centre(std::string_view text);

}  // namespace app
