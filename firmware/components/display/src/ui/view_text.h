#pragma once
// The copy table's words as the display slice's views use them (internal to the slice's *_view_copy.cpp files).
#include <array>
#include <string>
#include <string_view>

#include "copy/copy.h"

namespace display::ui::text {

inline std::string get_text(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

inline std::string format_text(copy::CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

}  // namespace display::ui::text
