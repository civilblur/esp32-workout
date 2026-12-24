// The SIBYL palette and metrics (ui_kit/palette.h; plan 3a task 2): the device mockups' colours as opaque RGB.
#include <doctest/doctest.h>

#include "ui_kit/palette.h"

TEST_CASE("the dark palette is the mockups' dark colours") {
  CHECK(ui_kit::kDarkRgb.background == 0x0B1016);
  CHECK(ui_kit::kDarkRgb.label == 0xF2F5F7);
  CHECK(ui_kit::kDarkRgb.secondary_label == 0x9A9EA2);
  CHECK(ui_kit::kDarkRgb.separator == 0x244B54);
  CHECK(ui_kit::kDarkRgb.accent == 0x5FD4E6);
  CHECK(ui_kit::kDarkRgb.accent_text == 0x5FD4E6);
  CHECK(ui_kit::kDarkRgb.accent_fill == 0x15282F);
  CHECK(ui_kit::kDarkRgb.warn == 0xE6B35F);
  CHECK(ui_kit::kDarkRgb.off == 0x3E4248);
}

TEST_CASE("the light palette is the mockups' light colours") {
  CHECK(ui_kit::kLightRgb.background == 0xFFFFFF);
  CHECK(ui_kit::kLightRgb.label == 0x0A0A0A);
  CHECK(ui_kit::kLightRgb.secondary_label == 0x676767);
  CHECK(ui_kit::kLightRgb.separator == 0x80CEDF);
  CHECK(ui_kit::kLightRgb.accent == 0x009DBF);
  CHECK(ui_kit::kLightRgb.accent_text == 0x00809C);
  CHECK(ui_kit::kLightRgb.accent_fill == 0xE0F3F7);
  CHECK(ui_kit::kLightRgb.warn == 0x9A6417);
  CHECK(ui_kit::kLightRgb.off == 0xC9C9C9);
}

TEST_CASE("the metrics are the mockups' metrics") {
  CHECK(ui_kit::kMargin == 20);
  CHECK(ui_kit::kRadius == 0);
  CHECK(ui_kit::kSmallRadius == 0);
  CHECK(ui_kit::kButtonHeight == 48);
}
