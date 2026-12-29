// MusicController: see music_controller.h.
#include "music_controller.h"

#include <algorithm>

#include "home_assistant/ui/ha_settings_views.h"
#include "media/ui/music_screen.h"
#include "trigger/ui/trigger_views.h"

namespace app::ui {

MusicController::MusicController(const AppPorts& ports, const HaSettingsController& ha_settings)
    : ports_(ports),
      ha_settings_(ha_settings),
      hold_(ports.media),
      taps_(ports.triggers, ports.home_assistant, ports.scheduler, [this] { update(); }) {}

MusicController::~MusicController() { *alive_ = false; }

void MusicController::show(lv_obj_t* content) {
  content_ = content;
  if (content_ == nullptr) return release();
  media::ui::MediaActions actions = make_media_actions(ports_.media);
  // Posted: the row may be built again for another number of buttons, which must not happen inside a button's tap.
  // The button is the one tapped, by id: a store change before the job may move the others.
  actions.on_trigger = [this, alive = std::weak_ptr<bool>(alive_)](size_t index) {
    if (alive.expired() || index >= buttons_.size()) return;
    ports_.scheduler.post_job([this, alive, id = buttons_[index].id] {
      if (!alive.expired()) tap_trigger(id);
    });
  };
  media::ui::fill_music(content_, make_view(), make_triggers(), std::move(actions));
  resume();
}

void MusicController::release() { hold_.give_back(); }

void MusicController::resume() {
  if (content_ == nullptr) return;
  const std::weak_ptr<bool> alive = alive_;
  hold_.take(
      [this, alive] {
        if (!alive.expired()) update();
      },
      [this, alive](int32_t) {
        // The position alone: a playing player, so no reason for its absence to work out.
        if (!alive.expired() && content_ != nullptr) {
          media::ui::update_music_position(content_, media::ui::make_media_view(ports_.media.get_state()));
        }
      });
  update();  // what changed while the slot was another's
}

media::ui::MediaView MusicController::make_view() const {
  const bool has_player = ::home_assistant::has_media_player(ha_settings_.get_settings());
  return media::ui::make_media_view(ports_.media.get_state(),
                                    ::home_assistant::to_media_off(ports_.home_assistant.get_status(), has_player));
}

media::ui::TriggersView MusicController::make_triggers() {
  buttons_ = ha_settings_.get_triggers();
  const std::optional<trigger::TriggerButton> workout_music = trigger::find_workout_music(ports_.training.get_state());
  return trigger::ui::make_triggers_view(buttons_, workout_music ? std::optional(workout_music->id) : std::nullopt,
                                         taps_.get_states(), ports_.home_assistant.get_status());
}

void MusicController::tap_trigger(const journal::RecordId& id) {
  if (content_ == nullptr) return;
  const auto button = std::ranges::find_if(buttons_, [&id](const trigger::TriggerButton& shown) {
    return shown.id == id;
  });
  if (button == buttons_.end()) return;  // gone meanwhile
  if (ports_.log) ports_.log("music: trigger tapped");
  taps_.tap(*button);
}

void MusicController::update() {
  if (content_ != nullptr) media::ui::update_music(content_, make_view(), make_triggers());
}

}  // namespace app::ui
