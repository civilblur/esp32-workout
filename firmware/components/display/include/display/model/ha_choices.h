// The Home Assistant choices (GLOSSARY "Home Assistant choices") as the screen takes them (ScreenService::set_watched).
// They live in the `ha_settings` record (app/service/ha_settings_controller.h); plan 6b kept them in NVS `display`
// under esp32-music-display's keys, which read_ha_choices still reads for the one-time move into the record.
#pragma once

#include <cstdint>
#include <optional>

#include "display/model/relative_brightness.h"
#include "home_assistant/model/entity_options.h"
#include "shared/model/setting.h"

namespace display {

struct HaChoices {
  std::optional<home_assistant::EntityOption> presence;  // the presence sensor; nullopt = none
  std::optional<home_assistant::EntityOption> light;     // the reference light; nullopt = none
  int32_t reference_max_pct = kDefaultLightStrongestPct;
};

// The choices plan 6b stored in NVS `display`. Of an entity only the id and name are kept; an empty id reads as none,
// a reference max outside 1–100 as 70.
HaChoices read_ha_choices(const shared::SettingsStore& settings);

}  // namespace display
