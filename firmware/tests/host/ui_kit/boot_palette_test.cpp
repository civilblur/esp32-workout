// The boot screen's colours (ui_kit/palette.h, BootRgb; Boot.dc.html "COLOUR BY STATE"): every text colour on the boot
// background passes 4.5:1, in both appearances.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>

#include "ui_kit/palette.h"

namespace {

double to_linear(uint32_t channel) {
  const double value = channel / 255.0;
  return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double get_luminance(uint32_t rgb) {
  return 0.2126 * to_linear((rgb >> 16) & 0xFF) + 0.7152 * to_linear((rgb >> 8) & 0xFF) + 0.0722 * to_linear(rgb & 0xFF);
}

double get_contrast(uint32_t a, uint32_t b) {
  const double la = get_luminance(a);
  const double lb = get_luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

void check_texts(const ui_kit::BootRgb& boot, const ui_kit::PaletteRgb& palette) {
  for (const uint32_t text : {boot.clear, boot.clouded, boot.safe, palette.label, palette.secondary_label, palette.warn}) {
    CAPTURE(text);
    CHECK(get_contrast(text, boot.background) >= 4.5);
  }
  CHECK(get_contrast(boot.background, boot.safe) >= 4.5);  // START AGAIN: the background's colour on the safe fill
}

}  // namespace

TEST_CASE("the dark boot colours are the mockup's") {
  CHECK(ui_kit::kBootDarkRgb.background == 0x060A0F);
  CHECK(ui_kit::kBootDarkRgb.clear == 0x5FD4E6);
  CHECK(ui_kit::kBootDarkRgb.clouded == 0xE6B35F);
  CHECK(ui_kit::kBootDarkRgb.safe == 0xFF4F7B);
}

TEST_CASE("every boot text passes 4.5:1 on the boot background, dark and light") {
  check_texts(ui_kit::kBootDarkRgb, ui_kit::kDarkRgb);
  check_texts(ui_kit::kBootLightRgb, ui_kit::kLightRgb);
}
