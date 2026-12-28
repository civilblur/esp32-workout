// Copied from esp32-music-display tests/host/trigger/trigger_call_test.cpp at 63816ace; changed: nothing
#include "trigger/model/trigger_call.h"

#include <doctest/doctest.h>

TEST_CASE("is_trigger_state_shown only for automations") {
  CHECK_FALSE(trigger::is_trigger_state_shown("script.shuffle"));  // Off only means not running now (UX 10)
  CHECK(trigger::is_trigger_state_shown("automation.lights"));
  CHECK_FALSE(trigger::is_trigger_state_shown("scene.evening"));
  CHECK_FALSE(trigger::is_trigger_state_shown("button.doorbell"));
}

TEST_CASE("make_trigger_call maps each domain to its service") {
  CHECK(trigger::make_trigger_call("script.bedtime").value().service == "turn_on");
  CHECK(trigger::make_trigger_call("script.bedtime").value().domain == "script");
  CHECK(trigger::make_trigger_call("scene.evening").value().service == "turn_on");
  CHECK(trigger::make_trigger_call("automation.lights").value().service == "trigger");
  CHECK(trigger::make_trigger_call("button.doorbell").value().service == "press");
  CHECK(trigger::make_trigger_call("input_button.go").value().domain == "input_button");
  CHECK(trigger::make_trigger_call("light.kitchen").error() == shared::Error::unsupported);
  CHECK(trigger::make_trigger_call("nodot").error() == shared::Error::unsupported);
}
