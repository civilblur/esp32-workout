// The Home Assistant choices (GLOSSARY "Home Assistant choices"), kept in NVS `display` under esp32-music-display's
// keys until the `ha_settings` record holds them (plan 6c).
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

// Of an entity only the id and name are kept; an empty id reads as none, a reference max outside 1–100 as 70.
HaChoices read_ha_choices(const shared::SettingsStore& settings);
// Writes every key; the first write that fails ends it.
shared::Result<void> write_ha_choices(shared::SettingsStore& settings, const HaChoices& choices);

}  // namespace display
