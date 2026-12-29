// Settings → HOME ASSISTANT's Notify action and Media player rows and pickers, and why MUSIC has no player
// (home_assistant/ui/ha_settings_views.h; Settings.dc.html, NotifyPicker.dc.html, Music.dc.html).
#include "home_assistant/ui/ha_settings_views.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>

#include "home_assistant/model/entity_domains.h"

using home_assistant::EntityOption;
using home_assistant::HaStatus;
using media::ui::MediaOff;

namespace {

EntityOption make_option(std::string_view entity_id, std::string_view name) {
  EntityOption option;
  option.entity_id = entity_id;
  option.name = name;
  return option;
}

}  // namespace

TEST_CASE("ha_settings_views: a notify action's name comes from its id") {
  CHECK(home_assistant::make_notify_name("notify.mobile_app_phone") == "Phone");
  CHECK(home_assistant::make_notify_name("notify.mobile_app_kitchen_tablet") == "Kitchen tablet");
  CHECK(home_assistant::make_notify_name("notify.persistent_notification") == "Persistent notification");
  CHECK(home_assistant::make_notify_name("notify.notify") == "Default notifier");
  CHECK(home_assistant::make_notify_name("notify.mobile_app_") == "Mobile app ");  // nothing after the prefix: kept
  CHECK(home_assistant::make_notify_row_text(std::nullopt) == "None");
  CHECK(home_assistant::make_notify_row_text(std::string("notify.mobile_app_phone")) == "Phone");
}

TEST_CASE("ha_settings_views: the notify picker lists /api/services' notify actions by their names, None first") {
  const home_assistant::PickerSpec spec = home_assistant::make_notify_picker_spec();
  CHECK(spec.title == "Notify action");
  REQUIRE(spec.domains.size() == 1);
  CHECK(spec.domains[0] == home_assistant::kNotifyDomain);
  CHECK(spec.pinned_label == std::optional<std::string>("None"));
  CHECK_FALSE(spec.shows_states);
  CHECK(spec.intro == "Gets the reminder and heads-up, once a day each.");
  REQUIRE(spec.to_name);
  CHECK(spec.to_name(make_option("notify.notify", "notify")) == "Default notifier");
}

TEST_CASE("ha_settings_views: the music player row and picker") {
  CHECK(home_assistant::make_music_player_row_text(std::nullopt) == "None");
  CHECK(home_assistant::make_music_player_row_text(make_option("media_player.living_room", "Living room speaker")) ==
        "Living room speaker");
  const home_assistant::PickerSpec spec = home_assistant::make_music_player_picker_spec();
  CHECK(spec.title == "Media player");
  REQUIRE(spec.domains.size() == 1);
  CHECK(spec.domains[0] == "media_player");
  CHECK(spec.has_player_state_filter);
  CHECK(spec.shows_states);
  CHECK(spec.pinned_label == std::optional<std::string>("None"));
}

TEST_CASE("ha_settings_views: the playback control and volume control rows and pickers") {
  using home_assistant::MediaEntityRow;
  const auto player = make_option("media_player.living_room", "Living room speaker");
  CHECK(home_assistant::make_media_entity_row_text(std::nullopt, true) == "Same as media player");
  CHECK(home_assistant::make_media_entity_row_text(std::nullopt, false) == "None");  // no music controls
  CHECK(home_assistant::make_media_entity_row_text(make_option("media_player.amp", "Amp"), true) == "Amp");
  // No Media player: None whatever is stored (kept for when one is picked).
  CHECK(home_assistant::make_media_entity_row_text(make_option("media_player.amp", "Amp"), false) == "None");
  home_assistant::PickerSpec spec = home_assistant::make_media_entity_picker_spec(MediaEntityRow::control, player);
  CHECK(spec.title == "Playback control");
  REQUIRE(spec.domains.size() == 1);
  CHECK(spec.domains[0] == "media_player");
  CHECK(spec.has_player_state_filter);
  CHECK(spec.pinned_label == std::optional<std::string>("Same as media player"));
  CHECK(spec.pinned_detail == "Living room speaker");  // the player it stands for
  spec = home_assistant::make_media_entity_picker_spec(MediaEntityRow::volume, std::nullopt);
  CHECK(spec.title == "Volume control");
  CHECK(spec.pinned_label == std::optional<std::string>("None"));
  CHECK(spec.pinned_detail == "None set");
}

TEST_CASE("ha_settings_views: why MUSIC has no player") {
  CHECK(home_assistant::to_media_off(HaStatus::unreachable, false) == MediaOff::not_set_up);
  CHECK(home_assistant::to_media_off(HaStatus::logged_out, false) == MediaOff::not_set_up);
  CHECK(home_assistant::to_media_off(HaStatus::logged_out, true) == MediaOff::logged_out);
  CHECK(home_assistant::to_media_off(HaStatus::unreachable, true) == MediaOff::unreachable);
  CHECK(home_assistant::to_media_off(HaStatus::connecting, true) == MediaOff::connecting);
  CHECK(home_assistant::to_media_off(HaStatus::connected, true) == MediaOff::unavailable);
}
