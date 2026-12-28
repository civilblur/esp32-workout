#pragma once
// What Settings → HOME ASSISTANT's Notify action and Media player rows and their pickers show (Settings.dc.html,
// NotifyPicker.dc.html; GLOSSARY "Notify action", "Media player"), and why MUSIC has no player, as plain data with
// every word from the copy table (no LVGL; src/ui/ha_settings_view_copy.cpp).
#include <optional>
#include <string>
#include <string_view>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/service/entity_picker_source.h"
#include "media/ui/media_view.h"

namespace home_assistant {

// A notify action's name, from its id (it has no friendly name): `notify.` and `mobile_app_` dropped, `_` to spaces,
// the first letter upper case (notify.mobile_app_phone → Phone); notify.notify, Home Assistant's own, is Default
// notifier.
std::string make_notify_name(std::string_view notify_action);
// The Notify row's value: the action's name, or None.
std::string make_notify_row_text(const std::optional<std::string>& notify_action);
// NOTIFY's picker: the notify actions of /api/services named by make_notify_name, None pinned first, the line that
// says what is sent.
PickerSpec make_notify_picker_spec();

// The Media player row's value: the player's name as stored, or None.
std::string make_music_player_row_text(const std::optional<EntityOption>& player);
// MUSIC PLAYER's picker: media players with their states, ALL / ACTIVE / AVAILABLE, None pinned first.
PickerSpec make_music_player_picker_spec();

// Why MUSIC and the media bar have no player: none chosen (whatever Home Assistant does: the controls come with it),
// else Home Assistant's status (connected: the player itself is unavailable or not reported yet).
media::ui::MediaOff to_media_off(HaStatus status, bool has_player);

}  // namespace home_assistant
