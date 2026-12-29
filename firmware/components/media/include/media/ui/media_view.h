#pragma once
// What MUSIC and the media bar show of a MediaState (pure: src/ui/media_view_copy.cpp), and of the trigger buttons the
// app hands them (GLOSSARY "Triggers row", "Trigger tap"): this slice knows no Home Assistant, so the app makes their
// words.
#include <cstdint>
#include <string>
#include <vector>

#include "media/model/media_state.h"

namespace media::ui {

// Why there is no player to control (Music.dc.html's place for the song): no Home Assistant or no player chosen,
// Home Assistant unreachable, logged out, still connecting, or the player itself unavailable.
enum class MediaOff { not_set_up, unreachable, logged_out, connecting, unavailable };

struct MediaView {
  bool is_available = false;  // else: the controls are disabled and `unavailable` shows
  bool is_playing = false;
  std::string status;  // "Playing" (in the accent) or "Paused" (dim)
  std::string title;   // the player's own words (MUSIC's title role upper-cases it; the media bar keeps it)
  std::string artist;
  std::string position;  // "02:14"; this, duration and volume are empty without a player
  std::string duration;  // "04:03"
  int32_t position_permille = 0;
  std::string volume_label;
  // The volume buttons' level (GLOSSARY "Volume buttons"): "45 %", Muted, or – before a level; empty without a player.
  std::string volume;
  int32_t volume_pct = 0;
  int32_t volume_segments = 0;  // of 10, lit up to the level (muted too: dim)
  bool is_volume_dim = false;   // muted, or the buttons off: the level dim
  // false: previous is hidden, its place kept (a player that has none). Without a player it shows, off.
  bool is_previous_shown = true;
  bool can_step_volume = false;  // false: − and + are off (the Volume control can't step)
  std::string unavailable;      // why there is nothing to control; empty when there is
  bool is_unavailable_warn = false;  // Home Assistant unreachable: in warn
};

MediaView make_media_view(const MediaState& state, MediaOff off = MediaOff::not_set_up);

// A trigger tap's phase: sending until Home Assistant answers, then done (2 s) or failed (4 s), then idle again.
enum class TriggerTap { idle, sending, done, failed };

// One trigger button as MUSIC's TRIGGERS row or the media bar's WORKOUT MUSIC button draws it.
struct TriggerButtonView {
  std::string label;              // the owner's own words (MUSIC upper-cases them)
  bool is_workout_music = false;  // the music glyph; else the bolt
  TriggerTap tap = TriggerTap::idle;  // sending: pressed; done: a check for the glyph; failed: the warning glyph, warn
  bool is_dim = false;            // Home Assistant away: dim, still tapped (the tap says why)

  bool operator==(const TriggerButtonView&) const = default;
};

// The words a tap says: Sending… (dim), Done, or why it failed (warn); empty: none.
struct TapWords {
  std::string text;
  bool is_warn = false;
  bool is_dim = false;
};

// MUSIC's TRIGGERS: the buttons in their order (none: no section) and the line beside the label.
struct TriggersView {
  std::string title;  // TRIGGERS
  std::vector<TriggerButtonView> buttons;
  TapWords said;
};

// The media bar's trigger buttons (GLOSSARY "Media bar"; owner 2026-12-29: "The triggers you add to the music page
// should also display as icon in the workout bottom row music control"), as glyphs: the workout music one first, then
// the others in MUSIC's order, at most kMaxBarTriggers. During a tap the song's two lines say the tapped button's label
// and the tap's words.
inline constexpr size_t kMaxBarTriggers = 3;
struct BarTriggersView {
  std::vector<TriggerButtonView> buttons;
  std::string said_label;  // the tapped button's label
  TapWords said;           // empty: the song (or why there is none) shows
};

}  // namespace media::ui
