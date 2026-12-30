#pragma once
// The app's one cut of a line too long for its width (UX review 2026-12-09), as pure text: the caller gives the
// function that measures a line (the label's font), so the host tests check where it cuts and what it trims.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace ui_kit {

// The width of text on one line, in px.
using MeasureLine = std::function<int32_t(std::string_view)>;

// text on one line: every run of line breaks ("\n", "\r") and the spaces around it is one space (none at the text's
// start or end), so SL text with a line break shows on the label's one line and is cut with "…".
std::string to_one_line(std::string_view text);

// A cut text's end before its "…": its trailing spaces, commas, periods, colons, "/", "(", "-", "–", "·" and "→"
// trimmed, and their CJK kin (U+3000 space, "、", "。", "，", "：", "・", "「", "『", "【", "《", "〈", "（", "〜"), again
// and again ("Radiohuset / …" and "Odenplan (…" read broken), whole characters only.
std::string trim_cut_end(std::string_view cut);

// text (on one line, to_one_line) cut to fit width_px: the longest prefix of whole UTF-8 characters, trimmed
// (trim_cut_end), then the one "…" (U+2026); the line itself when it fits; "…" alone when nothing else fits.
std::string fit_one_line(std::string_view text, int32_t width_px, const MeasureLine& measure);

}  // namespace ui_kit
