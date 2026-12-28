// The trigger buttons (Music.dc.html's TRIGGERS, SessionSet.dc.html's WORKOUT MUSIC): see ui_kit/widgets.h.
#include <algorithm>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kFixedButtonPx = 168;  // three buttons or more: about 2.5 show and the row scrolls sideways
constexpr int32_t kTwoButtons = 2;

// What the row keeps of its buttons: the tap and how many it was built for.
struct RowState {
  std::function<void(size_t)> on_tap;
  size_t count = 0;
};

lv_color_t get_color(TriggerLook look) {
  switch (look) {
    case TriggerLook::warn: return kColorWarn;
    case TriggerLook::dim: return kColorSecondaryLabel;
    case TriggerLook::normal:
    case TriggerLook::held: break;
  }
  return kColorLabel;
}

// A button: 1 px outline, Size::touch tall, the glyph and (unless there are none) the words, centred.
lv_obj_t* make_button_box(lv_obj_t* parent, bool has_words, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_height(button, size(Size::touch));
  if (!has_words) lv_obj_set_width(button, size(Size::touch));
  lv_obj_set_style_border_width(button, kSeparatorPx, 0);
  lv_obj_set_style_pad_hor(button, has_words ? kSpace8 : 0, 0);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(button, kSpace4, 0);
  lv_obj_set_style_bg_color(button, kColorAccentFill, 0);
  lv_obj_set_style_bg_color(button, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  internal::make_medium_icon(button, kIconBolt, kColorLabel);
  if (has_words) text_cut(button, Role::button, {});  // its width: apply_look's, from the words
  internal::set_on_tap(button, std::move(on_tap));
  return button;
}

void apply_look(lv_obj_t* button, std::string_view words, const char* glyph, TriggerLook look) {
  const lv_color_t color = get_color(look);
  lv_obj_set_style_border_color(button, look == TriggerLook::warn ? kColorWarn : kColorSeparator, 0);
  lv_obj_set_style_bg_opa(button, look == TriggerLook::held ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  // Held (sending): no second tap until the answer.
  if (look == TriggerLook::held) {
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_t* glyph_label = lv_obj_get_child(button, 0);
  lv_label_set_text_static(glyph_label, glyph);
  lv_obj_set_style_text_color(glyph_label, color, 0);
  if (lv_obj_get_child_count(button) > 1) {
    // As wide as the words, at most what the glyph leaves: a longer label ends in "…".
    lv_obj_t* words_label = lv_obj_get_child(button, 1);
    lv_obj_update_layout(button);
    const int32_t room = lv_obj_get_content_width(button) - internal::kMediumIconPx - kSpace4;
    lv_obj_set_width(words_label, std::max<int32_t>(0, std::min<int32_t>(text_width(Role::button, words) + 1, room)));
    lv_obj_update_layout(button);  // the label's new width, which set_text fits the words to
    set_text(words_label, words);
    // Cut: as wide as what it shows ("SHUFFLE P…"), so the glyph and the words stay centred as one.
    const int32_t shown = text_width(Role::button, lv_label_get_text(words_label)) + 1;
    if (shown < lv_obj_get_style_width(words_label, LV_PART_MAIN)) lv_obj_set_width(words_label, shown);
    lv_obj_set_style_text_color(words_label, color, 0);
  }
}

}  // namespace

lv_obj_t* make_trigger_row(lv_obj_t* parent) {
  lv_obj_t* row = line(parent, Gap::in_group);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, size(Size::touch));
  lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(row, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
  auto* state = new RowState;
  lv_obj_set_user_data(row, state);
  internal::on_event(row, LV_EVENT_DELETE, [state](lv_event_t*) { delete state; });
  return row;
}

void update_trigger_row(lv_obj_t* row, std::span<const TriggerButtonSpec> buttons,
                        std::function<void(size_t)> on_tap) {
  auto* state = static_cast<RowState*>(lv_obj_get_user_data(row));
  state->on_tap = std::move(on_tap);
  if (state->count != buttons.size()) {
    lv_obj_clean(row);
    state->count = buttons.size();
    for (size_t index = 0; index < buttons.size(); ++index) {
      lv_obj_t* button = make_button_box(row, true, [state, index] {
        if (state->on_tap) state->on_tap(index);
      });
      if (buttons.size() > kTwoButtons) {
        lv_obj_set_width(button, kFixedButtonPx);
      } else {
        lv_obj_set_width(button, 0);
        lv_obj_set_flex_grow(button, 1);
      }
    }
  }
  for (size_t index = 0; index < buttons.size(); ++index) {
    const TriggerButtonSpec& spec = buttons[index];
    apply_look(lv_obj_get_child(row, static_cast<int32_t>(index)), spec.words, spec.glyph, spec.look);
  }
}

lv_obj_t* make_trigger_button(lv_obj_t* parent, std::function<void()> on_tap) {
  return make_button_box(parent, false, std::move(on_tap));
}

void update_trigger_button(lv_obj_t* button, const char* glyph, TriggerLook look) {
  apply_look(button, {}, glyph, look);
}

}  // namespace ui_kit
