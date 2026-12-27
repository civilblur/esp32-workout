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

shared::Result<void> write_entity(shared::SettingsStore& settings, const shared::Setting<std::string>& id_setting,
                                  const shared::Setting<std::string>& name_setting,
                                  const std::optional<home_assistant::EntityOption>& option) {
  const std::string entity_id{option ? std::string_view{option->entity_id} : std::string_view{}};
  const std::string name{option ? std::string_view{option->name} : std::string_view{}};
  if (auto written = settings.write_setting(id_setting, entity_id); !written) return written;
  return settings.write_setting(name_setting, name);
}

}  // namespace

HaChoices read_ha_choices(const shared::SettingsStore& settings) {
  return {.presence = read_entity(settings, kPresenceEntitySetting, kPresenceNameSetting),
          .light = read_entity(settings, kReferenceLightEntitySetting, kReferenceLightNameSetting),
          .reference_max_pct = make_strongest_pct(settings.read_setting(kReferenceMaxSetting))};
}

shared::Result<void> write_ha_choices(shared::SettingsStore& settings, const HaChoices& choices) {
  if (auto written = write_entity(settings, kPresenceEntitySetting, kPresenceNameSetting, choices.presence); !written) {
    return written;
  }
  if (auto written = write_entity(settings, kReferenceLightEntitySetting, kReferenceLightNameSetting, choices.light);
      !written) {
    return written;
  }
  return settings.write_setting(kReferenceMaxSetting, choices.reference_max_pct);
}

}  // namespace display
