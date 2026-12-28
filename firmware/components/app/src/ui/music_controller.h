#pragma once
// MUSIC (internal to the app slice): shows the media port's player and sends it the taps, and the TRIGGERS row of
// the trigger buttons (GLOSSARY "Triggers row", "Trigger tap"). It holds the port's on_changed and on_position slots
// while its screen shows: a change redraws MUSIC in place, a position tick moves only the ring and the time. Runs on
// the main loop.
#include <memory>
#include <vector>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "app/ui/trigger_taps.h"
#include "lvgl.h"
#include "media/ui/media_view.h"
#include "media_slot_hold.h"
#include "trigger/model/trigger_record.h"

namespace app::ui {

class MusicController {
 public:
  // ha_settings: the trigger buttons and the chosen player; AppController's, which outlives this.
  MusicController(const AppPorts& ports, const HaSettingsController& ha_settings);
  ~MusicController();
  MusicController(const MusicController&) = delete;
  MusicController& operator=(const MusicController&) = delete;

  // MUSIC in the frame's content area; nullptr: the tab is left (the content goes with its screen).
  void show(lv_obj_t* content);
  // The slot given back while the content stays (another screen is about to take it), and taken again.
  void release();
  void resume();
  // The trigger buttons or Home Assistant's status changed: MUSIC in place, if it shows.
  void refresh() { update(); }

 private:
  void update();
  media::ui::MediaView make_view() const;
  media::ui::TriggersView make_triggers();
  void tap_trigger(const journal::RecordId& id);

  AppPorts ports_;
  const HaSettingsController& ha_settings_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;
  MediaSlotHold hold_;
  TriggerTaps taps_;
  std::vector<trigger::TriggerButton> buttons_;  // as TRIGGERS shows them
};

}  // namespace app::ui
