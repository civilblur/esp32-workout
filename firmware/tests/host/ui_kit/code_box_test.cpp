// Which look each code box has (ui_kit/model/code_box.h).
#include <doctest/doctest.h>

#include "ui_kit/model/code_box.h"

using ui_kit::CodeBoxState;
using ui_kit::get_code_box_state;

TEST_CASE("the typed boxes are filled, the next one has the caret, the rest are empty") {
  CHECK(get_code_box_state(3, 2, false, true) == CodeBoxState::filled);
  CHECK(get_code_box_state(3, 3, false, true) == CodeBoxState::caret);
  CHECK(get_code_box_state(3, 4, false, true) == CodeBoxState::empty);
  CHECK(get_code_box_state(0, 0, false, true) == CodeBoxState::caret);
}

TEST_CASE("a wrong code marks every box and shows no caret") {
  for (int32_t index = 0; index < 6; ++index) {
    CHECK(get_code_box_state(3, index, true, true) == CodeBoxState::wrong);
  }
}

TEST_CASE("no caret without has_caret, nor after a full code") {
  CHECK(get_code_box_state(3, 3, false, false) == CodeBoxState::empty);
  for (int32_t index = 0; index < 6; ++index) {
    CHECK(get_code_box_state(6, index, false, true) == CodeBoxState::filled);
  }
}
