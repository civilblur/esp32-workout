// open_search_layer, make_layer_notice: a quick choice layer with a search field and a docked keyboard
// (EntityPicker.dc.html).
#include <memory>
#include <string>
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kLayerMargin = kSpace12;  // open_layer's: the screen's edge to the frame
constexpr int32_t kLayerSidePx = kSpace16;  // the frame's inside edge to the field and the first segment

// The search field's children, in this order.
enum FieldChild : int32_t { kTextarea, kPlaceholder, kClear };

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// The placeholder while the field is empty, CLEAR while it is not.
void show_field_ends(lv_obj_t* field) {
  const bool is_empty = *lv_textarea_get_text(lv_obj_get_child(field, kTextarea)) == '\0';
  set_shown(lv_obj_get_child(field, kPlaceholder), is_empty);
  set_shown(lv_obj_get_child(field, kClear), !is_empty);
}

// As make_text_field's field, with CLEAR (text only, label colour) at the right end in a 48 px touch area.
lv_obj_t* make_search_field(lv_obj_t* parent, const SearchLayerSpec& spec) {
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_width(field, LV_PCT(100));
  lv_obj_set_style_bg_color(field, kColorBackground, 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  tags::tag(field, tags::Kind::widget);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* textarea = internal::make_field_textarea(field, "");
  internal::style_field(field, textarea);
  lv_obj_set_style_pad_right(field, 0, 0);  // CLEAR's touch area runs to the field's right edge

  lv_obj_t* hint = make_bilingual_label(field, {spec.placeholder, {}}, Role::item, Tone::quiet);
  lv_obj_add_flag(hint, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_width(hint, LV_PCT(80));
  lv_obj_align(hint, LV_ALIGN_LEFT_MID, internal::kCursorPx, 0);  // where the text starts
  internal::set_bilingual_colors(hint, kColorSecondaryLabel, kColorSecondaryLabel);

  lv_obj_t* clear = internal::make_box(field);
  lv_obj_set_height(clear, LV_PCT(100));
  lv_obj_set_style_min_width(clear, kMinTouchPx, 0);
  lv_obj_set_style_pad_hor(clear, kSpace12, 0);
  lv_obj_set_ext_click_area(clear, kSeparatorPx);
  tags::tag(clear, tags::Kind::widget);
  lv_obj_set_flex_flow(clear, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(clear, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_opa(clear, LV_OPA_40, LV_STATE_PRESSED);
  lv_obj_t* words = make_bilingual_label(clear, {spec.clear_words, {}}, Role::button);
  internal::fit_bilingual_to_text(words);
  internal::set_bilingual_colors(words, kColorLabel, kColorLabel);
  internal::set_on_tap(clear, [textarea, on_text_changed = spec.on_text_changed] {
    lv_textarea_set_text(textarea, "");
    if (on_text_changed) on_text_changed("");
  });

  show_field_ends(field);
  internal::on_event(textarea, LV_EVENT_VALUE_CHANGED, [field](lv_event_t*) { show_field_ends(field); });
  return field;
}

// The layer's box is the whole screen; while the keyboard shows, it stands at the box's bottom, inside the box but
// under its padding, which then ends the frame Gap::in_group above the keys.
void dock_keyboard(lv_obj_t* root, lv_obj_t* keyboard, bool is_shown) {
  const int32_t keys_height = lv_obj_get_style_height(keyboard, LV_PART_MAIN);
  if (is_shown) {
    lv_obj_set_style_pad_bottom(root, keys_height + gap(Gap::in_group), 0);
    lv_obj_set_pos(keyboard, -kLayerMargin, lv_obj_get_height(root) - kLayerMargin - keys_height);
  } else {
    lv_obj_set_style_pad_bottom(root, kLayerMargin, 0);
  }
}

}  // namespace

SearchLayer open_search_layer(lv_obj_t* screen, const SearchLayerSpec& spec) {
  SearchLayer made{.layer = open_layer(screen, spec.title, spec.on_close)};
  lv_obj_t* root = made.layer.root;
  lv_obj_t* body = made.layer.body;
  lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(body, 0, 0);
  lv_obj_t* column = stack(body, Gap::paragraph);
  lv_obj_set_height(column, LV_PCT(100));

  if (!spec.intro.empty()) {
    lv_obj_t* intro = stack(column, Gap::paragraph);
    lv_obj_set_style_pad_hor(intro, kLayerSidePx, 0);
    // Its own gap under it, so it stays when the search part is hidden (a logged-out picker).
    lv_obj_set_style_pad_ver(intro, gap(Gap::in_group), 0);
    paragraph(intro, Role::body, spec.intro, Tone::quiet);
  }
  made.search = stack(column, Gap::paragraph);
  lv_obj_set_style_pad_hor(made.search, kLayerSidePx, 0);
  lv_obj_set_style_pad_ver(made.search, gap(Gap::in_group), 0);
  if (!spec.intro.empty()) lv_obj_set_style_pad_top(made.search, 0, 0);  // the intro's bottom pad is the gap
  tags::tag(made.search, tags::Kind::container).is_whole = true;  // the parts touch: their edges, not the field's
  made.field = make_search_field(made.search, spec);

  // Scrolls sideways; its right edge is the frame's, so a segment past it shows cut there.
  made.segments = internal::make_box(column);
  lv_obj_set_width(made.segments, LV_PCT(100));
  lv_obj_set_style_pad_left(made.segments, kLayerSidePx, 0);
  lv_obj_set_style_pad_bottom(made.segments, gap(Gap::in_group), 0);
  lv_obj_add_flag(made.segments, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_scroll_dir(made.segments, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(made.segments, LV_SCROLLBAR_MODE_OFF);
  tags::tag(made.segments, tags::Kind::widget);

  separator(column);

  // A grouped list first in either part is a layer's list: flush with the frame, its rows inset inside.
  made.pinned = stack(column, Gap::paragraph);
  lv_obj_add_flag(made.pinned, internal::kLayerBodyFlag);
  made.rows = make_scroll_column(column);
  lv_obj_set_height(made.rows, 0);
  lv_obj_set_flex_grow(made.rows, 1);
  lv_obj_set_style_pad_all(made.rows, 0, 0);
  lv_obj_add_flag(made.rows, internal::kLayerBodyFlag);

  made.keyboard = make_keyboard(root, KeyboardMode::full, {.word = spec.return_word, .on_return = {}},
                                spec.on_text_changed);
  lv_obj_add_flag(made.keyboard, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_width(made.keyboard, lv_obj_get_width(screen));
  lv_obj_t* textarea = lv_obj_get_child(made.field, kTextarea);
  attach_keyboard(made.keyboard, made.field, textarea, false,
                  [root, keyboard = made.keyboard, on_shown = spec.on_keyboard_shown](bool is_shown) {
                    dock_keyboard(root, keyboard, is_shown);
                    if (on_shown) on_shown(is_shown);
                  });
  hide_keyboard_on_scroll(made.keyboard, made.rows);
  return made;
}

lv_obj_t* make_layer_notice(lv_obj_t* parent, std::string_view text, Tone tone, std::string_view action,
                            std::function<void()> on_action) {
  lv_obj_t* notice = stack(parent, Gap::between_cards);
  lv_obj_set_height(notice, LV_PCT(100));
  lv_obj_set_style_pad_hor(notice, kLayerSidePx, 0);
  lv_obj_set_flex_align(notice, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* words = paragraph(notice, Role::body, text, tone);
  lv_obj_set_style_text_align(words, LV_TEXT_ALIGN_CENTER, 0);
  if (!action.empty()) {
    make_button(notice, {std::string(action), {}}, ButtonStyle::filled, std::move(on_action), nullptr, true);
  }
  return notice;
}

lv_obj_t* make_layer_footnote(lv_obj_t* parent, std::string_view text) {
  lv_obj_t* box = stack(parent, Gap::paragraph);
  lv_obj_set_style_pad_hor(box, kLayerSidePx, 0);
  lv_obj_set_style_pad_ver(box, gap(Gap::under_header), 0);
  lv_obj_t* words = paragraph(box, Role::body, text, Tone::quiet);
  lv_obj_set_style_text_align(words, LV_TEXT_ALIGN_CENTER, 0);
  return box;
}

}  // namespace ui_kit
