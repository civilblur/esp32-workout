// make_save_group: an editor page's "Unsaved changes" and SAVE at the header's right end.
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// The group's children, in this order.
enum GroupChild : int32_t { kWords, kButton };

}  // namespace

lv_obj_t* make_save_group(lv_obj_t* header, std::string_view unsaved_words, std::string_view save_words,
                          std::function<void()> on_save) {
  lv_obj_t* group = line(header, Gap::in_line);
  place_in_bar(group, BarPlace::end);
  text(group, Role::label, unsaved_words, Tone::quiet);
  lv_obj_t* button =
      make_button(group, {std::string(save_words), {}}, ButtonStyle::filled, std::move(on_save));
  // As wide as its word.
  internal::fit_bilingual_to_text(lv_obj_get_child(button, 0));
  lv_obj_set_width(button, LV_SIZE_CONTENT);
  update_save_group(group, false);
  return group;
}

void update_save_group(lv_obj_t* group, bool is_dirty) { update_save_group(group, is_dirty, is_dirty); }

void update_save_group(lv_obj_t* group, bool is_dirty, bool can_save) {
  lv_obj_t* words = lv_obj_get_child(group, kWords);
  if (is_dirty) {
    lv_obj_remove_flag(words, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(words, LV_OBJ_FLAG_HIDDEN);
  }
  set_button_enabled(lv_obj_get_child(group, kButton), can_save);
}

}  // namespace ui_kit
