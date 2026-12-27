#pragma once
// Shared by music_screen.cpp and media_bar.cpp.
#include <functional>
#include <utility>

#include "lvgl.h"
#include "media/ui/media_view.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"

namespace media::ui {

inline void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// Calls call for each tap on obj (a ui_kit widget that takes no callback); freed with obj. Only for an object being
// made: never add a callback to one handling an event.
inline void set_tap(lv_obj_t* obj, std::function<void()> call) {
  auto* owned = new std::function<void()>(std::move(call));
  lv_obj_add_event_cb(
      obj,
      [](lv_event_t* e) {
        const std::function<void()> tapped = *static_cast<std::function<void()>*>(lv_event_get_user_data(e));
        if (tapped) tapped();
      },
      LV_EVENT_CLICKED, owned);
  lv_obj_add_event_cb(
      obj, [](lv_event_t* e) { delete static_cast<std::function<void()>*>(lv_event_get_user_data(e)); },
      LV_EVENT_DELETE, owned);
}

// A trigger button's glyph: the check when done, the warning when it failed, else the music glyph for the workout
// music and the bolt for every other (Music.dc.html).
inline const char* get_trigger_glyph(const TriggerButtonView& button) {
  if (button.tap == TriggerTap::done) return ui_kit::kIconCheck;
  if (button.tap == TriggerTap::failed) return ui_kit::kIconWarning;
  return button.is_workout_music ? ui_kit::kIconQueueMusic : ui_kit::kIconBolt;
}

inline ui_kit::TriggerLook get_trigger_look(const TriggerButtonView& button) {
  if (button.tap == TriggerTap::sending) return ui_kit::TriggerLook::held;
  if (button.tap == TriggerTap::failed) return ui_kit::TriggerLook::warn;
  return button.is_dim ? ui_kit::TriggerLook::dim : ui_kit::TriggerLook::normal;
}

inline ui_kit::Tone get_words_tone(const TapWords& words) {
  if (words.is_warn) return ui_kit::Tone::warn;
  return words.is_dim ? ui_kit::Tone::quiet : ui_kit::Tone::normal;
}

}  // namespace media::ui
