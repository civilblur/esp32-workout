// make_media_bar, update_media_bar: see media/ui/music_screen.h.
#include <utility>

#include "media/ui/music_screen.h"
#include "parts.h"
#include "ui_kit/widgets.h"

namespace media::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

struct Parts {
  lv_obj_t* previous = nullptr;
  lv_obj_t* ring = nullptr;
  lv_obj_t* next = nullptr;
  lv_obj_t* title = nullptr;
  lv_obj_t* artist = nullptr;
  lv_obj_t* message = nullptr;
};

}  // namespace

lv_obj_t* make_media_bar(lv_obj_t* slot, const MediaView& view, MediaActions actions) {
  lv_obj_t* bar = ui_kit::line(slot, Gap::under_header);
  lv_obj_set_size(bar, LV_PCT(100), LV_PCT(100));
  ui_kit::set_inset_sides(bar, ui_kit::Inset::screen);
  ui_kit::set_left_edge(bar, Gap::under_header);  // the glyph stands inside its button
  auto* parts = new Parts;
  lv_obj_set_user_data(bar, parts);  // update_media_bar's; freed with the screen
  lv_obj_add_event_cb(
      bar, [](lv_event_t* e) { delete static_cast<Parts*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, parts);

  lv_obj_t* controls = ui_kit::line(bar, Gap::paragraph);
  parts->previous = ui_kit::make_skip_button(controls, false, false, std::move(actions.on_previous));
  parts->ring = ui_kit::make_play_ring(controls, false);
  set_tap(parts->ring, std::move(actions.on_play_pause));
  parts->next = ui_kit::make_skip_button(controls, true, false, std::move(actions.on_next));

  lv_obj_t* words = ui_kit::stack(bar, Gap::paragraph);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);
  lv_obj_set_height(words, LV_SIZE_CONTENT);
  parts->title = ui_kit::text_cut(words, Role::body, view.title);
  parts->artist = ui_kit::text_cut(words, Role::body, view.artist, Tone::quiet);
  parts->message = ui_kit::paragraph(words, Role::body, view.unavailable, Tone::quiet);

  update_media_bar(bar, view);
  return bar;
}

void update_media_bar(lv_obj_t* bar, const MediaView& view) {
  const Parts& parts = *static_cast<const Parts*>(lv_obj_get_user_data(bar));
  set_shown(parts.title, view.is_available);
  set_shown(parts.artist, view.is_available);
  set_shown(parts.message, !view.is_available);
  ui_kit::set_text(parts.title, view.title);
  ui_kit::set_text(parts.artist, view.artist);
  ui_kit::set_skip_button_enabled(parts.previous, view.is_available);
  ui_kit::update_play_ring(parts.ring, view.position_permille, view.is_playing, view.is_available);
  ui_kit::set_skip_button_enabled(parts.next, view.is_available);
}

}  // namespace media::ui
