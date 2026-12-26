#include "display/model/ha_choices.h"

#include <doctest/doctest.h>

#include "display/model/display_settings.h"
#include "fakes/memory_kv_store.h"

using display::HaChoices;

TEST_CASE("ha choices read as none with reference max 70 from an empty store") {
  MemoryKvStore store;
  const HaChoices choices = display::read_ha_choices(shared::SettingsStore{store});
  CHECK_FALSE(choices.presence);
  CHECK_FALSE(choices.light);
  CHECK(choices.reference_max_pct == 70);
}

TEST_CASE("ha choices round trip under esp32-music-display's keys") {
  MemoryKvStore store;
  shared::SettingsStore settings{store};
  REQUIRE(display::write_ha_choices(
      settings, {.presence = home_assistant::EntityOption{.entity_id = "binary_sensor.office", .name = "Office"},
                 .light = home_assistant::EntityOption{.entity_id = "light.desk", .name = "Desk"},
                 .reference_max_pct = 55}));
  CHECK(*store.read_string("presence_entity") == "binary_sensor.office");
  CHECK(*store.read_string("presence_name") == "Office");
  CHECK(*store.read_string("rel_light") == "light.desk");
  CHECK(*store.read_string("rel_light_name") == "Desk");
  CHECK(*store.read_string("rel_strongest") == "55");

  const HaChoices choices = display::read_ha_choices(settings);
  REQUIRE(choices.presence);
  CHECK(choices.presence->entity_id == "binary_sensor.office");
  CHECK(choices.presence->name == "Office");
  REQUIRE(choices.light);
  CHECK(choices.light->entity_id == "light.desk");
  CHECK(choices.light->name == "Desk");
  CHECK(choices.reference_max_pct == 55);
}

TEST_CASE("ha choices with nothing chosen clear what was stored") {
  MemoryKvStore store;
  shared::SettingsStore settings{store};
  REQUIRE(display::write_ha_choices(settings,
                                    {.presence = home_assistant::EntityOption{.entity_id = "binary_sensor.office"},
                                     .light = home_assistant::EntityOption{.entity_id = "light.desk"}}));
  REQUIRE(display::write_ha_choices(settings, {}));
  const HaChoices choices = display::read_ha_choices(settings);
  CHECK_FALSE(choices.presence);
  CHECK_FALSE(choices.light);
}

TEST_CASE("ha choices read a reference max outside 1 to 100 as 70") {
  MemoryKvStore store;
  const shared::SettingsStore settings{store};
  for (const char* stored : {"0", "101", "-5", "x"}) {
    REQUIRE(store.write_string("rel_strongest", stored));
    CHECK(display::read_ha_choices(settings).reference_max_pct == 70);
  }
}

TEST_CASE("ha choices leave the screen floor and light off settings at their defaults") {
  MemoryKvStore store;
  const shared::SettingsStore settings{store};
  CHECK(settings.read_setting(display::kScreenFloorSetting) == 10);
  CHECK(settings.read_setting(display::kLightOffScreenOffSetting));
  CHECK(display::kScreenFloorSetting.key == "rel_least");
  CHECK(display::kLightOffScreenOffSetting.key == "rel_light_off");
}
