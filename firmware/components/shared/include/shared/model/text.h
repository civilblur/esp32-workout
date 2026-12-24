#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace shared {

// The text cut to at most max_bytes, at a UTF-8 character boundary (never half a letter).
std::string truncate_utf8(std::string_view text, size_t max_bytes);

}  // namespace shared
