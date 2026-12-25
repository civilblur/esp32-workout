#pragma once
// Shared by music_screen.cpp and media_bar.cpp.
#include <functional>
#include <utility>

#include "lvgl.h"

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

}  // namespace media::ui
