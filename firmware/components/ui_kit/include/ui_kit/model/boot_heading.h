#pragma once
// The boot screen's heading (copy row boot_heading): "SIBYL SYSTEM OS V" and the flashed version. Pure.
#include <string>
#include <string_view>

namespace ui_kit {

// "SIBYL SYSTEM OS V1.2.3" for "1.2.3" (the V is capital).
std::string make_boot_heading(std::string_view version);

}  // namespace ui_kit
