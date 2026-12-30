#include "ui_kit/text_fit.h"

#include <array>
#include <vector>

namespace ui_kit {
namespace {

constexpr std::string_view kEllipsis = "\u2026";  // "…"

bool is_line_break(char c) { return c == '\n' || c == '\r'; }

// The characters trimmed before the "…" (trim_cut_end), the multi-byte ones as their whole UTF-8 sequences.
constexpr std::array<std::string_view, 23> kTrimmedEnds = {
    " ", ",", ".", ":", "/", "(", "-",
    "\u2013",  // "–"
    "\u00b7",  // "·"
    "\u2192",  // "→"
    // CJK media metadata (ui_kit/cjk_font.h): the ideographic space, comma and full stop, the middle dot, the opening
    // brackets and the wave dash read broken before "…" as their Latin kin do; Chinese titles use the full-width comma
    // and colon and the 【 】『 』《 》〈 〉 brackets.
    "\u3000", "\u3001", "\u3002", "\u30fb", "\u300c", "\uff08", "\u301c",
    "\uff0c", "\uff1a", "\u3010", "\u300e", "\u300a", "\u3008",
};

}  // namespace

std::string to_one_line(std::string_view text) {
  std::string line;
  line.reserve(text.size());
  size_t index = 0;
  while (index < text.size()) {
    if (!is_line_break(text[index])) {
      line += text[index++];
      continue;
    }
    // A line break: the spaces before it, it and every break and space after it become one space.
    while (!line.empty() && line.back() == ' ') line.pop_back();
    while (index < text.size() && (is_line_break(text[index]) || text[index] == ' ')) ++index;
    if (!line.empty() && index < text.size()) line += ' ';
  }
  return line;
}

std::string trim_cut_end(std::string_view cut) {
  bool is_trimmed = true;
  while (is_trimmed) {
    is_trimmed = false;
    for (const std::string_view end : kTrimmedEnds) {
      if (cut.ends_with(end)) {
        cut.remove_suffix(end.size());
        is_trimmed = true;
      }
    }
  }
  return std::string(cut);
}

std::string fit_one_line(std::string_view text, int32_t width_px, const MeasureLine& measure) {
  const std::string line = to_one_line(text);
  if (measure(line) <= width_px) return line;
  std::vector<size_t> ends;  // every character boundary after the first character
  for (size_t index = 1; index <= line.size(); ++index) {
    if (index == line.size() || (static_cast<unsigned char>(line[index]) & 0xC0) != 0x80) ends.push_back(index);
  }
  const auto make = [&line](size_t end) {
    return trim_cut_end(std::string_view(line).substr(0, end)) + std::string(kEllipsis);
  };
  // Binary search over the character ends: a longer prefix is never narrower once trimmed and cut.
  size_t low = 0;  // ends[low - 1] fits (0: none does)
  size_t high = ends.size();
  while (low < high) {
    const size_t middle = (low + high + 1) / 2;
    if (measure(make(ends[middle - 1])) <= width_px) {
      low = middle;
    } else {
      high = middle - 1;
    }
  }
  return low == 0 ? std::string(kEllipsis) : make(ends[low - 1]);
}

}  // namespace ui_kit
