// make_media_bar, update_media_bar, update_media_bar_position: see media/ui/music_screen.h.
#include <utility>

#include "media/ui/music_screen.h"
#include "parts.h"
#include "ui_kit/cjk_font.h"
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
  lv_obj_t* workout_music = nullptr;  // WORKOUT MUSIC: hidden when no button is marked so
};

}  // namespace

lv_obj_t* make_media_bar(lv_obj_t* slot, const MediaView& view, const WorkoutMusicView& workout_music,
                         MediaActions actions) {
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
  ui_kit::use_cjk_fallback(parts->title);  // the song's words can be Chinese, Japanese, Korean
  ui_kit::use_cjk_fallback(parts->artist);
  parts->message = ui_kit::paragraph(words, Role::body, view.unavailable, Tone::quiet);

  parts->workout_music = ui_kit::make_trigger_button(bar, std::move(actions.on_workout_music));

  update_media_bar(bar, view, workout_music);
  return bar;
}

void update_media_bar(lv_obj_t* bar, const MediaView& view, const WorkoutMusicView& workout_music) {
  const Parts& parts = *static_cast<const Parts*>(lv_obj_get_user_data(bar));
  // A tap's words take the song's two lines: the button's label, then Sending… / Done / why it failed.
  const bool is_tap_said = workout_music.is_shown && !workout_music.said.text.empty();
  const bool has_lines = view.is_available || is_tap_said;
  set_shown(parts.title, has_lines);
  set_shown(parts.artist, has_lines);
  set_shown(parts.message, !has_lines);
  ui_kit::set_text(parts.title, is_tap_said ? workout_music.button.label : view.title);
  ui_kit::set_text(parts.artist, is_tap_said ? workout_music.said.text : view.artist);
  ui_kit::set_tone(parts.artist, is_tap_said ? get_words_tone(workout_music.said) : Tone::quiet);
  ui_kit::set_text(parts.message, view.unavailable);
  ui_kit::set_tone(parts.message, view.is_unavailable_warn ? Tone::warn : Tone::quiet);
  ui_kit::set_skip_button_enabled(parts.previous, view.is_available && view.is_previous_shown);
  lv_obj_set_style_opa(parts.previous, view.is_previous_shown ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  ui_kit::update_play_ring(parts.ring, view.position_permille, view.is_playing, view.is_available);
  ui_kit::set_skip_button_enabled(parts.next, view.is_available);
  set_shown(parts.workout_music, workout_music.is_shown);
  if (workout_music.is_shown) {
    ui_kit::update_trigger_button(parts.workout_music, get_trigger_glyph(workout_music.button),
                                  get_trigger_look(workout_music.button));
  }
}

void update_media_bar_position(lv_obj_t* bar, const MediaView& view) {
  const Parts& parts = *static_cast<const Parts*>(lv_obj_get_user_data(bar));
  ui_kit::update_play_ring(parts.ring, view.position_permille, view.is_playing, view.is_available);
}

}  // namespace media::ui
