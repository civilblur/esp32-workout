// MusicController: see music_controller.h.
#include "music_controller.h"

#include "media/ui/music_screen.h"

namespace app::ui {

MusicController::MusicController(const AppPorts& ports) : ports_(ports), hold_(ports.media) {}

MusicController::~MusicController() { *alive_ = false; }

void MusicController::show(lv_obj_t* content) {
  content_ = content;
  if (content_ == nullptr) return release();
  media::ui::fill_music(content_, media::ui::make_media_view(ports_.media.get_state()),
                        make_media_actions(ports_.media));
  resume();
}

void MusicController::release() { hold_.give_back(); }

void MusicController::resume() {
  if (content_ == nullptr) return;
  hold_.take([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) update();
  });
  update();  // what changed while the slot was another's
}

void MusicController::update() {
  if (content_ != nullptr) media::ui::update_music(content_, media::ui::make_media_view(ports_.media.get_state()));
}

}  // namespace app::ui
