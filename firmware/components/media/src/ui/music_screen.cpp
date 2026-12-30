// fill_music, update_music, update_music_position: see media/ui/music_screen.h.
#include <array>
#include <utility>
#include <vector>

#include "media/ui/music_screen.h"
#include "parts.h"
#include "ui_kit/cjk_font.h"
#include "ui_kit/widgets.h"

namespace media::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

constexpr std::string_view kWidestPercent = "100 %";  // the value's slot

struct Parts {
  lv_obj_t* status = nullptr;
  lv_obj_t* bars = nullptr;
  lv_obj_t* word = nullptr;
  lv_obj_t* title = nullptr;
  lv_obj_t* artist = nullptr;
  lv_obj_t* message = nullptr;
  lv_obj_t* position = nullptr;
  lv_obj_t* previous = nullptr;
  lv_obj_t* ring = nullptr;
  lv_obj_t* next = nullptr;
  lv_obj_t* duration = nullptr;
  lv_obj_t* volume = nullptr;
  lv_obj_t* percent = nullptr;
  lv_obj_t* triggers = nullptr;  // TRIGGERS: hidden without buttons
  lv_obj_t* triggers_said = nullptr;
  lv_obj_t* trigger_row = nullptr;
  std::function<void(size_t)> on_trigger;
};

// "45 %": the unit dim; the number too when the player's volume can't be set from here.
std::array<ui_kit::TextPart, 2> make_percent_parts(const MediaView& view) {
  const size_t space = view.volume.find(' ');
  const Tone tone = view.is_available && view.can_set_volume ? Tone::normal : Tone::quiet;
  return {ui_kit::TextPart{view.volume.substr(0, space), tone},
          ui_kit::TextPart{space == std::string::npos ? "" : view.volume.substr(space), Tone::quiet}};
}

// One side of the ring: what stands beside it, against it.
lv_obj_t* make_side(lv_obj_t* row, bool is_left) {
  lv_obj_t* side = ui_kit::line(row, Gap::under_header);
  lv_obj_set_width(side, 0);
  lv_obj_set_flex_grow(side, 1);
  lv_obj_set_flex_align(side, is_left ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  return side;
}

// TRIGGERS: the label and the tap's words on one line, the buttons under it.
void make_triggers(lv_obj_t* root, Parts& parts) {
  parts.triggers = ui_kit::stack(root, Gap::tight);
  lv_obj_set_height(parts.triggers, LV_SIZE_CONTENT);
  ui_kit::set_gap_before(parts.triggers, Gap::columns);
  lv_obj_t* heading = ui_kit::line(parts.triggers, Gap::columns);
  lv_obj_set_width(heading, LV_PCT(100));
  lv_obj_set_height(heading, ui_kit::line_box(Role::body));
  ui_kit::text(heading, Role::label, {}, Tone::quiet);
  parts.triggers_said = ui_kit::text_cut(heading, Role::body, {});
  lv_obj_set_width(parts.triggers_said, 0);
  lv_obj_set_flex_grow(parts.triggers_said, 1);
  parts.trigger_row = ui_kit::make_trigger_row(parts.triggers);
}

void update_triggers(const Parts& parts, const TriggersView& triggers) {
  set_shown(parts.triggers, !triggers.buttons.empty());
  ui_kit::set_text(lv_obj_get_child(lv_obj_get_child(parts.triggers, 0), 0), triggers.title);
  ui_kit::set_text(parts.triggers_said, triggers.said.text);
  ui_kit::set_tone(parts.triggers_said, get_words_tone(triggers.said));
  std::vector<ui_kit::TriggerButtonSpec> specs;
  for (const TriggerButtonView& button : triggers.buttons) {
    specs.push_back({.words = button.label, .glyph = get_trigger_glyph(button), .look = get_trigger_look(button)});
  }
  ui_kit::update_trigger_row(parts.trigger_row, specs, parts.on_trigger);
}

}  // namespace

void fill_music(lv_obj_t* content, const MediaView& view, const TriggersView& triggers, MediaActions actions) {
  lv_obj_t* root = ui_kit::stack(content, Gap::paragraph);
  lv_obj_set_height(root, LV_SIZE_CONTENT);
  auto* parts = new Parts;
  lv_obj_set_user_data(root, parts);  // update_music's; freed with the screen
  lv_obj_add_event_cb(
      root, [](lv_event_t* e) { delete static_cast<Parts*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, parts);

  // The song, the same height with and without a player: the ring stays where it is.
  lv_obj_t* song = ui_kit::stack(root, Gap::tight);
  lv_obj_set_height(song, ui_kit::line_box(Role::label) + ui_kit::line_box(Role::title) +
                              ui_kit::line_box(Role::body) + 2 * ui_kit::gap(Gap::tight));
  parts->status = ui_kit::line(song, Gap::in_group);
  lv_obj_set_height(parts->status, ui_kit::line_box(Role::label));
  parts->bars = ui_kit::make_level_bars(parts->status);
  parts->word = ui_kit::text(parts->status, Role::label, view.status);
  parts->title = ui_kit::text_cut(song, Role::title, view.title);
  parts->artist = ui_kit::text_cut(song, Role::body, view.artist);
  ui_kit::use_cjk_fallback(parts->title);  // the song's words can be Chinese, Japanese, Korean
  ui_kit::use_cjk_fallback(parts->artist);
  parts->message = ui_kit::paragraph(song, Role::body, view.unavailable, Tone::quiet);

  lv_obj_t* controls = ui_kit::line(root, Gap::paragraph);
  lv_obj_set_width(controls, LV_PCT(100));
  ui_kit::set_gap_before(controls, Gap::in_group);
  lv_obj_t* left = make_side(controls, true);
  parts->position = ui_kit::text(left, Role::label, view.position);
  parts->previous = ui_kit::make_skip_button(left, false, true, std::move(actions.on_previous));
  parts->ring = ui_kit::make_play_ring(controls, true);
  set_tap(parts->ring, std::move(actions.on_play_pause));
  lv_obj_t* right = make_side(controls, false);
  parts->next = ui_kit::make_skip_button(right, true, true, std::move(actions.on_next));
  parts->duration = ui_kit::text(right, Role::label, view.duration);

  lv_obj_t* volume = ui_kit::stack(root, Gap::tight);
  lv_obj_set_height(volume, LV_SIZE_CONTENT);
  ui_kit::set_gap_before(volume, Gap::under_header);
  ui_kit::text(volume, Role::label, view.volume_label);
  lv_obj_t* row = ui_kit::line(volume, Gap::columns);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, ui_kit::size(Size::control));
  parts->volume = ui_kit::make_volume_bar(row, std::move(actions.on_volume));
  lv_obj_set_width(parts->volume, 0);
  lv_obj_set_flex_grow(parts->volume, 1);
  lv_obj_t* value = ui_kit::line(row, Gap::paragraph);
  lv_obj_set_width(value, ui_kit::text_width(Role::body, kWidestPercent));
  lv_obj_set_flex_align(value, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  parts->percent = ui_kit::text_line(value, Role::body, make_percent_parts(view));

  parts->on_trigger = std::move(actions.on_trigger);
  make_triggers(root, *parts);

  update_music(content, view, triggers);
}

void update_music(lv_obj_t* content, const MediaView& view, const TriggersView& triggers) {
  lv_obj_t* root = lv_obj_get_child(content, 0);
  if (root == nullptr) return;
  const Parts& parts = *static_cast<const Parts*>(lv_obj_get_user_data(root));
  const bool is_available = view.is_available;
  set_shown(parts.status, is_available);
  set_shown(parts.title, is_available);
  set_shown(parts.artist, is_available);
  set_shown(parts.message, !is_available);
  ui_kit::update_level_bars(parts.bars, view.is_playing);
  ui_kit::set_text(parts.word, view.status);
  ui_kit::set_tone(parts.word, view.is_playing ? Tone::accent : Tone::quiet);
  ui_kit::set_text(parts.title, view.title);
  ui_kit::set_text(parts.artist, view.artist);
  ui_kit::set_text(parts.position, view.position);
  ui_kit::set_tone(parts.position, is_available ? Tone::label : Tone::quiet);
  ui_kit::set_text(parts.duration, view.duration);
  ui_kit::set_tone(parts.message, view.is_unavailable_warn ? Tone::warn : Tone::quiet);
  ui_kit::set_text(parts.message, view.unavailable);
  // A player without previous: the button hidden, its place kept so the ring stays centred.
  ui_kit::set_skip_button_enabled(parts.previous, is_available && view.is_previous_shown);
  lv_obj_set_style_opa(parts.previous, view.is_previous_shown ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  ui_kit::update_play_ring(parts.ring, view.position_permille, view.is_playing, is_available);
  ui_kit::set_skip_button_enabled(parts.next, is_available);
  // The level shown is the Volume level's (GLOSSARY); a slide sets the Volume control's. A fixed volume is a readout:
  // its level lit dim (R45).
  ui_kit::update_volume_bar(parts.volume, view.volume_pct, is_available && view.can_set_volume,
                            is_available && !view.can_set_volume);
  ui_kit::update_text_line(parts.percent, make_percent_parts(view));
  update_triggers(parts, triggers);
}

void update_music_position(lv_obj_t* content, const MediaView& view) {
  lv_obj_t* root = lv_obj_get_child(content, 0);
  if (root == nullptr) return;
  const Parts& parts = *static_cast<const Parts*>(lv_obj_get_user_data(root));
  ui_kit::set_text(parts.position, view.position);
  ui_kit::update_play_ring(parts.ring, view.position_permille, view.is_playing, view.is_available);
}

}  // namespace media::ui
