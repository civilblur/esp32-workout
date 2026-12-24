#include <doctest/doctest.h>

#include "ui_kit/model/boot_heading.h"

TEST_CASE("the boot heading is the name and V with the version") {
  CHECK(ui_kit::make_boot_heading("0.0.0") == "SIBYL SYSTEM OS V0.0.0");
  CHECK(ui_kit::make_boot_heading("1.2.3") == "SIBYL SYSTEM OS V1.2.3");
}
