// open_takeover: see reminder/ui/takeover_screen.h.
#include "reminder/ui/takeover_screen.h"

#include <vector>

#include "ui_kit/roles.h"
#include "ui_kit/text_case.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace reminder::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::TextPart;
using ui_kit::Tone;

}  // namespace

lv_obj_t* open_takeover(const TakeoverView& view) {
  lv_obj_t* root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(root);
  lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(root, ui_kit::kColorBackground, 0);
  lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
  // Takes every press, so nothing under it is tapped unseen; only DISMISS acts.
  lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_move_to_index(root, 0);  // behind a wake overlay on the top layer

  lv_obj_t* column = ui_kit::stack(root, Gap::between_groups);
  lv_obj_set_size(column, LV_PCT(100), LV_PCT(100));
  ui_kit::set_inset(column, ui_kit::Inset::screen);
  ui_kit::set_layout_key(column, "reminder.takeover");

  // The block, centred in the room above DISMISS.
  lv_obj_t* body = ui_kit::stack(column, Gap::between_groups);
  lv_obj_set_height(body, 0);
  lv_obj_set_flex_grow(body, 1);
  lv_obj_set_flex_align(body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_t* last = ui_kit::stack(body, Gap::tight);
  lv_obj_set_height(last, LV_SIZE_CONTENT);
  ui_kit::text(last, Role::label, view.figure_label);
  const std::vector<TextPart> figure{{view.days, view.is_overdue ? Tone::warn : Tone::normal},
                                     {" " + ui_kit::to_upper_latin1(view.unit), Tone::quiet, Role::body}};
  ui_kit::text_line(last, Role::numeral, figure);

  lv_obj_t* notice = ui_kit::stack(body, Gap::tight);
  lv_obj_set_height(notice, LV_SIZE_CONTENT);
  ui_kit::text(notice, Role::label, view.kind, Tone::warn);
  ui_kit::paragraph(notice, Role::title, view.message, Tone::warn);

  // A row tall, not the 48 px button: one deliberate, full-width target for a screen tapped from across the room.
  lv_obj_t* button = ui_kit::make_button(column, {view.dismiss, {}}, ui_kit::ButtonStyle::filled, view.on_dismiss);
  lv_obj_set_height(button, ui_kit::size(ui_kit::Size::row));
  return root;
}

}  // namespace reminder::ui
