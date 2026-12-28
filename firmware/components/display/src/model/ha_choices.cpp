#include "display/model/ha_choices.h"

#include <string>

#include "display/model/display_settings.h"

namespace display {
namespace {

std::optional<home_assistant::EntityOption> read_entity(const shared::SettingsStore& settings,
                                                        const shared::Setting<std::string>& id_setting,
                                                        const shared::Setting<std::string>& name_setting) {
  const std::string entity_id = settings.read_setting(id_setting);
  if (entity_id.empty()) return std::nullopt;
  const std::string name = settings.read_setting(name_setting);
  return home_assistant::EntityOption{.entity_id = entity_id.c_str(), .name = name.c_str(), .state = {}};
}

}  // namespace

HaChoices read_ha_choices(const shared::SettingsStore& settings) {
  return {.presence = read_entity(settings, kPresenceEntitySetting, kPresenceNameSetting),
          .light = read_entity(settings, kReferenceLightEntitySetting, kReferenceLightNameSetting),
          .reference_max_pct = make_strongest_pct(settings.read_setting(kReferenceMaxSetting))};
}

}  // namespace display
