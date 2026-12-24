#include "ui_kit/text_case.h"

namespace ui_kit {

std::string to_upper_latin1(std::string_view utf8) {
  std::string out;
  out.reserve(utf8.size());
  for (std::size_t index = 0; index < utf8.size(); ++index) {
    const auto byte = static_cast<unsigned char>(utf8[index]);
    if (byte >= 'a' && byte <= 'z') {
      out.push_back(static_cast<char>(byte - 'a' + 'A'));
    } else if (byte == 0xC3 && index + 1 < utf8.size()) {
      // U+00C0-U+00FF is 0xC3 0x80-0xBF; the lower letters are 0xA0-0xBE, minus U+00F7 (0xB7).
      const auto next = static_cast<unsigned char>(utf8[index + 1]);
      out.push_back(static_cast<char>(byte));
      out.push_back(static_cast<char>(next >= 0xA0 && next <= 0xBE && next != 0xB7 ? next - 0x20 : next));
      ++index;
    } else {
      out.push_back(static_cast<char>(byte));
    }
  }
  return out;
}

}  // namespace ui_kit
