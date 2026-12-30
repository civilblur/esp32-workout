// The Home Assistant settings rows' words and pickers: see home_assistant/ui/ha_settings_views.h.
#include <array>
#include <string>

#include "copy/copy.h"
#include "home_assistant/model/entity_domains.h"
#include "home_assistant/ui/ha_settings_views.h"

namespace home_assistant {
namespace {

std::string get_words(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

constexpr std::string_view kNotifyPrefix = "notify.";
constexpr std::string_view kMobileAppPrefix = "mobile_app_";
constexpr std::string_view kDefaultNotify = "notify";

constexpr std::array<std::string_view, 1> kNotifyDomains{kNotifyDomain};

}  // namespace

std::string make_notify_name(std::string_view notify_action) {
  std::string_view service = notify_action;
  if (service.starts_with(kNotifyPrefix)) service.remove_prefix(kNotifyPrefix.size());
  if (service == kDefaultNotify) return get_words(copy::CopyId::notify_default);
  if (service.starts_with(kMobileAppPrefix) && service.size() > kMobileAppPrefix.size()) {
    service.remove_prefix(kMobileAppPrefix.size());
  }
  std::string name(service);
  for (char& character : name) {
    if (character == '_') character = ' ';
  }
  if (!name.empty() && name.front() >= 'a' && name.front() <= 'z') {
    name.front() = static_cast<char>(name.front() - 'a' + 'A');
  }
  return name;
}

std::string make_notify_row_text(const std::optional<std::string>& notify_action) {
  return notify_action ? make_notify_name(*notify_action) : get_words(copy::CopyId::picker_none);
}

PickerSpec make_notify_picker_spec() {
  return {.title = get_words(copy::CopyId::ha_notify_action),
          .domains = kNotifyDomains,
          .has_player_state_filter = false,
          .pinned_label = get_words(copy::CopyId::picker_none),
          .keep = {},
          .shows_states = false,
          .to_state_text = {},
          .is_state_shown = {},
          .to_name = [](const EntityOption& option) { return make_notify_name(option.entity_id); },
          .intro = get_words(copy::CopyId::notify_line)};
}

std::string make_music_player_row_text(const std::optional<EntityOption>& player) {
  return player ? std::string(player->name) : get_words(copy::CopyId::picker_none);
}

PickerSpec make_music_player_picker_spec() {
  return {.title = get_words(copy::CopyId::ha_media_player),
          .domains = kMediaPlayerDomains,
          .has_player_state_filter = true,
          .pinned_label = get_words(copy::CopyId::picker_none),
          .keep = {},
          .shows_states = true,
          .to_state_text = {}};
}

std::string make_media_entity_row_text(const std::optional<EntityOption>& entity, bool has_player) {
  if (!has_player) return get_words(copy::CopyId::picker_none);
  return entity ? std::string(entity->name) : get_words(copy::CopyId::ha_same_as_player);
}

void set_same_as_player_row(PickerSpec& spec, const std::optional<EntityOption>& player) {
  spec.pinned_label = get_words(player ? copy::CopyId::ha_same_as_player : copy::CopyId::picker_none);
  spec.pinned_detail = player ? std::string(player->name) : get_words(copy::CopyId::ha_no_player_set);
}

PickerSpec make_media_entity_picker_spec(MediaEntityRow row, const std::optional<EntityOption>& player) {
  PickerSpec spec = make_music_player_picker_spec();
  spec.title = get_words(row == MediaEntityRow::control ? copy::CopyId::ha_media_control : copy::CopyId::ha_media_volume);
  set_same_as_player_row(spec, player);
  return spec;
}

std::string make_volume_level_row_text(const HaSettings& settings) {
  if (!has_media_player(settings)) return get_words(copy::CopyId::picker_none);
  return settings.media_volume_level ? std::string(settings.media_volume_level->name)
                                     : get_words(copy::CopyId::ha_same_as_volume);
}

PickerSpec make_volume_level_picker_spec(const HaSettings& settings) {
  PickerSpec spec = make_music_player_picker_spec();
  spec.title = get_words(copy::CopyId::ha_media_volume_level);
  if (!settings.media_player) {
    set_same_as_player_row(spec, std::nullopt);
    return spec;
  }
  const EntityOption& stands_for = settings.media_volume ? *settings.media_volume : *settings.media_player;
  spec.pinned_label = get_words(copy::CopyId::ha_same_as_volume);
  spec.pinned_detail = std::string(stands_for.name);
  return spec;
}

media::ui::MediaOff to_media_off(HaStatus status, bool has_player) {
  if (!has_player) return media::ui::MediaOff::not_set_up;
  switch (status) {
    case HaStatus::logged_out: return media::ui::MediaOff::logged_out;
    case HaStatus::unreachable: return media::ui::MediaOff::unreachable;
    case HaStatus::connecting: return media::ui::MediaOff::connecting;
    case HaStatus::connected: break;
  }
  return media::ui::MediaOff::unavailable;
}

}  // namespace home_assistant
