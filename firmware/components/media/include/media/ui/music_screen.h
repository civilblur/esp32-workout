#pragma once
// MUSIC (Music.dc.html) and the session screen's media bar (SessionSet.dc.html's bottom strip), built from a
// MediaView and the trigger buttons' views. Both change in place: an update never makes, deletes or re-registers
// anything, except MUSIC's TRIGGERS row when its number of buttons changes.
#include <cstddef>
#include <cstdint>
#include <functional>

#include "lvgl.h"
#include "media/ui/media_view.h"

namespace media::ui {

// What the controls do. Kept by the widgets and freed with them.
struct MediaActions {
  std::function<void()> on_play_pause;
  std::function<void()> on_previous;
  std::function<void()> on_next;
  std::function<void(bool is_up)> on_volume_step;  // MUSIC's only: − (false) or + (true)
  std::function<void(size_t index)> on_trigger = {};  // MUSIC's TRIGGERS: the button at index of the view's
  std::function<void(size_t index)> on_bar_trigger = {};  // the media bar's: the button at index of its view's
};

// Fills the frame's content area (empty) with MUSIC; update_music shows a newer view on it, update_music_position
// only the position (the ring and the time: a playing player's tick, MediaSource::on_position).
void fill_music(lv_obj_t* content, const MediaView& view, const TriggersView& triggers, MediaActions actions);
void update_music(lv_obj_t* content, const MediaView& view, const TriggersView& triggers);
void update_music_position(lv_obj_t* content, const MediaView& view);

// The media bar in the strip given to it (session::ui::get_media_slot); update_media_bar shows a newer view on the
// bar make_media_bar returned, update_media_bar_position only its ring.
lv_obj_t* make_media_bar(lv_obj_t* slot, const MediaView& view, const BarTriggersView& triggers,
                         MediaActions actions);
void update_media_bar(lv_obj_t* bar, const MediaView& view, const BarTriggersView& triggers);
void update_media_bar_position(lv_obj_t* bar, const MediaView& view);

}  // namespace media::ui
