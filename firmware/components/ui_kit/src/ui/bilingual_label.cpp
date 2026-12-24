// make_bilingual_label.
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {

lv_obj_t* make_bilingual_label(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone) {
  lv_obj_t* box = stack(parent, Gap::paragraph);
  internal::make_line_label(box, text.primary, role, tone);
  if (!text.secondary.empty()) internal::make_line_label(box, text.secondary, Role::caption);
  return box;
}

}  // namespace ui_kit
