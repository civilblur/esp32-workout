#pragma once
// MUSIC (Music.dc.html) and the session screen's media bar (SessionSet.dc.html's bottom strip), built from a
// MediaView. Both change in place: an update never makes, deletes or re-registers anything.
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
  std::function<void(int32_t pct)> on_volume;  // MUSIC's only
};

// Fills the frame's content area (empty) with MUSIC; update_music shows a newer view on it.
void fill_music(lv_obj_t* content, const MediaView& view, MediaActions actions);
void update_music(lv_obj_t* content, const MediaView& view);

// The media bar in the strip given to it (session::ui::get_media_slot); update_media_bar shows a newer view on the
// bar make_media_bar returned.
lv_obj_t* make_media_bar(lv_obj_t* slot, const MediaView& view, MediaActions actions);
void update_media_bar(lv_obj_t* bar, const MediaView& view);

}  // namespace media::ui
