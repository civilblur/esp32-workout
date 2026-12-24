#pragma once
// Upper-casing for the label, button and title roles (the copy table keeps its case; the role upper-cases on screen).
#include <string>
#include <string_view>

namespace ui_kit {

// a-z and the Latin-1 lower letters U+00E0-U+00FE (not U+00F7) become their capitals; "ß" (U+00DF), "ÿ" (U+00FF),
// digits, punctuation and every other byte stay as they are. UTF-8 in, UTF-8 out.
std::string to_upper_latin1(std::string_view utf8);

}  // namespace ui_kit
