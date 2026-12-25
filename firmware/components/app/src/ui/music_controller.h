#pragma once
// MUSIC (internal to the app slice): shows the media port's player and sends it the taps. It holds the port's one
// on_changed slot while its screen shows. Runs on the main loop.
#include <memory>

#include "app/app.h"
#include "lvgl.h"
#include "media_slot_hold.h"

namespace app::ui {

class MusicController {
 public:
  explicit MusicController(const AppPorts& ports);
  ~MusicController();
  MusicController(const MusicController&) = delete;
  MusicController& operator=(const MusicController&) = delete;

  // MUSIC in the frame's content area; nullptr: the tab is left (the content goes with its screen).
  void show(lv_obj_t* content);
  // The slot given back while the content stays (another screen is about to take it), and taken again.
  void release();
  void resume();

 private:
  void update();

  AppPorts ports_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;
  MediaSlotHold hold_;
};

}  // namespace app::ui
