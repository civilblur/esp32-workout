// Copied from esp32-music-display tests/host/home_assistant/value_placeholder_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/value_placeholder.h"

#include <doctest/doctest.h>

using home_assistant::make_value_placeholder;

TEST_CASE("make_value_placeholder gives numbers dots and their unit, spaced as the value") {
  CHECK(make_value_placeholder("sensor.office_co2", "carbon_dioxide", "ppm") == "···· ppm");
  CHECK(make_value_placeholder("sensor.hall_temperature", "temperature", "°C") == "····°C");
  CHECK(make_value_placeholder("sensor.hall_humidity", "humidity", "%") == "····%");
  CHECK(make_value_placeholder("sensor.desk_power", "", "W") == "···· W");
  CHECK(make_value_placeholder("input_number.target", "", "") == "····");  // unit not known yet
}

TEST_CASE("make_value_placeholder keeps the distinct formats") {
  CHECK(make_value_placeholder("time.alarm", "", "") == "··:··:··");
  CHECK(make_value_placeholder("sensor.next_bin_day", "date", "") == "····-··-··");
  CHECK(make_value_placeholder("sensor.last_boot", "timestamp", "") == "····-··-·· ··:··:··");
  CHECK(make_value_placeholder("script.shuffle", "", "") == "[ ······· ]");
  CHECK(make_value_placeholder("sensor.washer_phase", "enum", "") == "[ ······· ]");
  CHECK(home_assistant::to_value_placeholder(home_assistant::ValueFormat::hex_colour, "") == "#······");
}
