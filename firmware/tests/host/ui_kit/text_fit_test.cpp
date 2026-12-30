#include <string>
#include <string_view>

#include "doctest/doctest.h"
#include "ui_kit/text_fit.h"

using ui_kit::fit_one_line;
using ui_kit::to_one_line;
using ui_kit::trim_cut_end;

namespace {

// Every character (UTF-8) 10 px wide, the "…" too.
int32_t measure(std::string_view text) {
  int32_t width = 0;
  for (const char c : text) {
    if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) width += 10;
  }
  return width;
}

}  // namespace

TEST_CASE("a line that fits is shown whole") {
  CHECK(fit_one_line("Slussen", 70, measure) == "Slussen");
  CHECK(fit_one_line("", 0, measure).empty());
}

TEST_CASE("a line too long ends in the one ellipsis") {
  CHECK(fit_one_line("Södersjukhuset", 60, measure) == "Söder…");  // 5 characters and "…"
}

TEST_CASE("the cut never splits a character") {
  const std::string cut = fit_one_line("Åkeshovs slott", 30, measure);
  CHECK(cut == "Åk…");
  CHECK(fit_one_line("旺角東站月台", 40, measure) == "旺角東…");
}

TEST_CASE("nothing fits: the ellipsis alone") {
  CHECK(fit_one_line("Slussen", 5, measure) == "…");
  CHECK(fit_one_line("/ Slussen", 20, measure) == "…");  // "/" is trimmed, nothing is left
}

TEST_CASE("line breaks become one space, so the cut line ends in the ellipsis") {
  CHECK(to_one_line("Spår 2\nbyts") == "Spår 2 byts");
  CHECK(to_one_line("Spår 2 \r\n\r\n  byts") == "Spår 2 byts");
  CHECK(to_one_line("\nSpår 2\n") == "Spår 2");
  CHECK(to_one_line("Slussen") == "Slussen");
  // "Spår 2 byts" is 11 characters: measured as the one line it shows, not by its widest line.
  CHECK(fit_one_line("Spår 2\nbyts mot spår 3", 110, measure) == "Spår 2 byt…");
  CHECK(fit_one_line("Spår 2\nbyts", 110, measure) == "Spår 2 byts");
}

TEST_CASE("the cut's end drops spaces, commas, periods and colons") {
  CHECK(trim_cut_end("Södersjukhuset, ") == "Södersjukhuset");
  CHECK(trim_cut_end("Karolinska sjukh.") == "Karolinska sjukh");
  CHECK(trim_cut_end("17 Gröna linjen:") == "17 Gröna linjen");
}

TEST_CASE("the cut's end drops slashes, brackets, dashes, dots and arrows, again and again") {
  CHECK(trim_cut_end("→ Radiohuset / Ruddammen /") == "→ Radiohuset / Ruddammen");
  CHECK(trim_cut_end("Odenplan (") == "Odenplan");
  CHECK(trim_cut_end("Kista-") == "Kista");
  CHECK(trim_cut_end("Kista – ") == "Kista");                  // "–"
  CHECK(trim_cut_end("Eriks födelsedag · ") == "Eriks födelsedag");  // "·"
  CHECK(trim_cut_end("→ ") == "");                                   // "→ "
  CHECK(trim_cut_end("Slussen, / ( - : .") == "Slussen");
  CHECK(trim_cut_end("Slussen") == "Slussen");
}

TEST_CASE("the trim keeps a character that only looks like a trimmed one in its bytes") {
  CHECK(trim_cut_end("Slussen¶") == "Slussen¶");  // "¶" (C2 B6), not "·" (C2 B7)
  CHECK(trim_cut_end("A←") == "A←");              // "←" (E2 86 90), not "→"
}

TEST_CASE("a fitted cut reads whole: no broken punctuation before the ellipsis") {
  // "Odenplan (Vasagatan)" at 100 px: 9 characters and "…" would be "Odenplan (…".
  CHECK(fit_one_line("Odenplan (Vasagatan)", 100, measure) == "Odenplan…");
  CHECK(fit_one_line("→ Radiohuset / Ruddammen", 140, measure) == "→ Radiohuset…");
  CHECK(fit_one_line("Kista – Akalla", 80, measure) == "Kista…");
}

TEST_CASE("a cut CJK line loses its trailing ideographic punctuation before the ellipsis") {
  CHECK(trim_cut_end("緒方恵美、") == "緒方恵美");
  CHECK(trim_cut_end("夜に駆ける。") == "夜に駆ける");
  CHECK(trim_cut_end("新世紀〜") == "新世紀");
  CHECK(trim_cut_end("アイドル「") == "アイドル");
  CHECK(trim_cut_end("春・") == "春");
  CHECK(trim_cut_end("歌（") == "歌");
  CHECK(trim_cut_end("歌\u3000") == "歌");
  CHECK(fit_one_line("高橋洋子、林原めぐみ", 60, measure) == "高橋洋子…");  // 5 characters fit with "…": the "、" goes
  CHECK(trim_cut_end("周杰倫，") == "周杰倫");
  CHECK(trim_cut_end("晴天：") == "晴天");
  CHECK(trim_cut_end("周杰倫【") == "周杰倫");
  CHECK(trim_cut_end("歌『") == "歌");
  CHECK(trim_cut_end("歌《") == "歌");
  CHECK(trim_cut_end("歌〈") == "歌");
  CHECK(fit_one_line("周杰倫，晴天", 50, measure) == "周杰倫…");
}
