#pragma once
// What the Notify action row (the Rest alarm on Home Assistant page), Settings → Media's Media player, Playback
// control, Volume control and Volume level rows and their pickers show (Settings.dc.html, NotifyPicker.dc.html; GLOSSARY "Notify action", "Media entities"), and why MUSIC has no player, as plain data with
// every word from the copy table (no LVGL; src/ui/ha_settings_view_copy.cpp).
#include <optional>
#include <string>
#include <string_view>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/model/ha_settings_record.h"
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

// Which of the two rows after the Media player.
enum class MediaEntityRow { control, volume, level };
// The Playback control or Volume control row's value: with no Media player None, whatever is stored (no music
// controls without one; the choice is kept for when one is picked); else the entity's name, or Same as media player.
std::string make_media_entity_row_text(const std::optional<EntityOption>& entity, bool has_player);
// The pinned first row of a picker whose empty choice is the Media player: Same as media player over the player's
// name; with no Media player None over None set.
void set_same_as_player_row(PickerSpec& spec, const std::optional<EntityOption>& player);
// Its picker: as the Media player's, titled by the row, set_same_as_player_row in place of None.
PickerSpec make_media_entity_picker_spec(MediaEntityRow row, const std::optional<EntityOption>& player);

// The Volume level row (GLOSSARY "Volume level"): None with no Media player; else the entity's name, or Same as volume
// control.
std::string make_volume_level_row_text(const HaSettings& settings);
// Its picker: the media players, Same as volume control pinned first over the entity it stands for now (the Volume
// control's name, else the Media player's; None over None set with no Media player).
PickerSpec make_volume_level_picker_spec(const HaSettings& settings);

// Why MUSIC and the media bar have no player: none chosen (whatever Home Assistant does: the controls come with it),
// else Home Assistant's status (connected: the player itself is unavailable or not reported yet).
media::ui::MediaOff to_media_off(HaStatus status, bool has_player);

}  // namespace home_assistant
