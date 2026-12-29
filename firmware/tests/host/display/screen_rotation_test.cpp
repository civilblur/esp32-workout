// Copied from esp32-music-display tests/host/screen_schedule/screen_rotation_test.cpp at 63816ace; changed: namespace
// display; the text is the copy table's (screen_views_test.cpp); the index and the stored value are new.
#include <doctest/doctest.h>

#include "display/model/display_settings.h"
#include "display/model/screen_rotation.h"
#include "fakes/memory_kv_store.h"

TEST_CASE("make_rotation_deg keeps the four rotations and reads anything else as 0") {
  for (const int32_t rotation_deg : display::kScreenRotationsDeg) {
    CHECK(display::make_rotation_deg(rotation_deg) == rotation_deg);
  }
  CHECK(display::make_rotation_deg(45) == 0);
  CHECK(display::make_rotation_deg(-90) == 0);
  CHECK(display::make_rotation_deg(360) == 0);
}

TEST_CASE("get_rotation_index is the segment's place, an unknown value 0°'s") {
  CHECK(display::get_rotation_index(0) == 0);
  CHECK(display::get_rotation_index(90) == 1);
  CHECK(display::get_rotation_index(180) == 2);
  CHECK(display::get_rotation_index(270) == 3);
  CHECK(display::get_rotation_index(45) == 0);
}

TEST_CASE("read_rotation_deg: missing is 0, a stored rotation is kept, anything else reads as 0") {
  MemoryKvStore store;
  CHECK(display::read_rotation_deg(shared::SettingsStore{store}) == 0);
  REQUIRE(store.write_string("rotation_deg", "180"));
  CHECK(display::read_rotation_deg(shared::SettingsStore{store}) == 180);
  REQUIRE(store.write_string("rotation_deg", "45"));
  CHECK(display::read_rotation_deg(shared::SettingsStore{store}) == 0);
  REQUIRE(store.write_string("rotation_deg", "ninety"));
  CHECK(display::read_rotation_deg(shared::SettingsStore{store}) == 0);
}
