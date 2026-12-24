#include <string>

#include "doctest/doctest.h"
#include "ui_kit/text_case.h"

using ui_kit::to_upper_latin1;

TEST_CASE("to_upper_latin1 upper-cases ASCII and the Latin-1 lower letters") {
  CHECK(to_upper_latin1("join") == "JOIN");
  CHECK(to_upper_latin1("café") == "CAFÉ");
  CHECK(to_upper_latin1("åäö") == "ÅÄÖ");
  CHECK(to_upper_latin1("v1.1.0") == "V1.1.0");
}

TEST_CASE("to_upper_latin1 leaves everything else unchanged") {
  CHECK(to_upper_latin1("ß") == "ß");
  CHECK(to_upper_latin1("ÿ") == "ÿ");
  CHECK(to_upper_latin1("÷") == "÷");
  CHECK(to_upper_latin1("網") == "網");
  CHECK(to_upper_latin1("") == "");
  CHECK(to_upper_latin1("Café 網 7") == "CAFÉ 網 7");
}
