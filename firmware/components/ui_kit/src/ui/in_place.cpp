// The in-place updates' setters (roles.h "In-place updates") and ShownScreen: a screen on show changes through the
// objects it kept as handles, never by a fresh build (design "Screen updates").
#include <string>

#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {

void update_text(lv_obj_t* label, std::string_view text, Tone tone) {
  if (std::string* whole = internal::get_cut_text(label)) {
    if (*whole != text) internal::set_cut_text(label, whole, text);
  } else if (std::string_view(lv_label_get_text(label)) != text) {
    lv_label_set_text(label, std::string(text).c_str());
  }
  const tags::Tag* tag = tags::get_tag(label);
  const lv_color_t color = text_color(tag != nullptr ? tag->role : Role::body, tone);
  if (!lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN), color)) {
    lv_obj_set_style_text_color(label, color, 0);
  }
}

void ShownScreen::load(lv_obj_t* screen) {
  screen_ = screen;
  lv_obj_add_event_cb(
      screen,
      [](lv_event_t* e) {
        auto* shown = static_cast<ShownScreen*>(lv_event_get_user_data(e));
        if (shown->screen_ == lv_event_get_current_target(e)) shown->screen_ = nullptr;
      },
      LV_EVENT_DELETE, this);
  lv_screen_load(screen);
}

bool ShownScreen::is_on_show() const { return screen_ != nullptr && lv_screen_active() == screen_; }

}  // namespace ui_kit
