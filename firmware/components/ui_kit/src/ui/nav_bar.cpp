// make_status_line and make_nav_bar: the status bar (the clock at the left, a status word at the right, a line under
// it) and the page header (back, title, a line under it).
#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kBackPadLeft = kSpace8;     // the header's left padding with a back
constexpr int32_t kBackTargetPx = kSpace48;   // the back's touch target
constexpr int32_t kChevronPx = 20;            // font_icon_tab
constexpr int32_t kLabelBackPadRight = kSpace8;
constexpr int32_t kLabelBackPadLeft = kSpace4;
constexpr uint32_t kPillIndex = 2;            // the status bar's third child
constexpr int32_t kPillDotPx = kSpace8;

// A box that darkens to accent_fill while pressed, tappable with on_tap.
lv_obj_t* make_back_target(lv_obj_t* bar, std::function<void()> on_back) {
  lv_obj_t* back = internal::make_box(bar);
  lv_obj_set_style_bg_color(back, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(back, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(back, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(back, tags::Kind::container);
  internal::set_on_tap(back, std::move(on_back));
  return back;
}

// The line under a bar, drawn as the bar's bottom border (inside its height).
void add_bottom_line(lv_obj_t* bar) {
  lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(bar, kSeparatorPx, 0);
  lv_obj_set_style_border_color(bar, kColorSeparator, 0);
}

lv_obj_t* make_status_part(lv_obj_t* bar, Tone tone) {
  const std::array<TextPart, 1> parts{TextPart{std::string(), tone}};
  return text_line(bar, Role::label, parts);
}

bool set_status_part(lv_obj_t* bar, uint32_t index, std::string_view text, Tone tone) {
  if (lv_obj_get_child_count(bar) <= index) return false;
  const std::array<TextPart, 1> parts{TextPart{std::string(text), tone}};
  return update_text_line(lv_obj_get_child(bar, static_cast<int32_t>(index)), parts);
}

// The pill's callback, kept beside the object: set anew without adding an event callback (the pill may be set from
// its own tap).
struct PillState {
  std::function<void()> on_tap;
};

// The room the pill's words have, centred between the clock and the status word.
int32_t get_pill_words_room(lv_obj_t* bar) {
  lv_obj_update_layout(bar);
  const int32_t side = std::max(lv_obj_get_width(lv_obj_get_child(bar, 0)),
                                lv_obj_get_width(lv_obj_get_child(bar, 1)));
  return lv_obj_get_content_width(bar) - 2 * (side + gap(Gap::columns)) - kPillDotPx - gap(Gap::in_line);
}

lv_obj_t* make_pill(lv_obj_t* bar) {
  lv_obj_t* pill = line(bar, Gap::in_line);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_PCT(100));
  place_in_bar(pill, BarPlace::middle);
  lv_obj_set_style_bg_color(pill, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, LV_STATE_PRESSED);
  // 44 px of touch over the 32 px bar: LVGL looks for a child outside its parent only when the parent both lets it
  // overflow and declares that much extra draw size.
  const int32_t extra = (size(Size::control) - size(Size::status_bar)) / 2 + kSeparatorPx;
  lv_obj_set_ext_click_area(pill, extra);
  lv_obj_add_flag(bar, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  internal::on_event(bar, LV_EVENT_REFR_EXT_DRAW_SIZE,
                     [extra](lv_event_t* e) { lv_event_set_ext_draw_size(e, extra); });
  lv_obj_refresh_ext_draw_size(bar);

  lv_obj_t* dot = internal::make_box(pill);
  lv_obj_set_size(dot, kPillDotPx, kPillDotPx);
  lv_obj_set_style_bg_color(dot, kColorAccent, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  tags::tag(dot, tags::Kind::widget);
  text_cut(pill, Role::label, {}, Tone::accent);

  auto* state = new PillState;
  lv_obj_set_user_data(pill, state);
  internal::on_event(pill, LV_EVENT_DELETE, [state](lv_event_t*) { delete state; });
  internal::set_on_tap(pill, [state] {
    const std::function<void()> on_tap = state->on_tap;  // a copy: the call may set the pill again
    if (on_tap) on_tap();
  });
  return pill;
}

}  // namespace

void set_status_pill(lv_obj_t* status_line, std::string_view words, std::function<void()> on_tap) {
  const bool is_made = lv_obj_get_child_count(status_line) > kPillIndex;
  if (!is_made && words.empty()) return;
  lv_obj_t* pill = is_made ? lv_obj_get_child(status_line, static_cast<int32_t>(kPillIndex)) : make_pill(status_line);
  if (words.empty()) {
    lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);
  if (on_tap) {
    lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_state(pill, LV_STATE_PRESSED);
  }
  static_cast<PillState*>(lv_obj_get_user_data(pill))->on_tap = std::move(on_tap);
  lv_obj_t* label = lv_obj_get_child(pill, 1);
  lv_obj_set_width(label, std::min(text_width(Role::label, words), get_pill_words_room(status_line)));
  set_text(label, words);
}

lv_obj_t* make_status_line(lv_obj_t* parent) {
  lv_obj_t* bar = internal::make_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), size(Size::status_bar));
  set_inset_sides(bar, Inset::screen);
  add_bottom_line(bar);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(bar, tags::Kind::container);
  make_status_part(bar, Tone::label);   // the clock
  make_status_part(bar, Tone::normal);  // the status word
  return bar;
}

bool set_status_clock(lv_obj_t* status_line, std::string_view text) {
  return set_status_part(status_line, 0, text, Tone::label);
}

bool set_status_word(lv_obj_t* status_line, std::string_view text) {
  return set_status_part(status_line, 1, text, Tone::normal);
}

lv_obj_t* make_nav_bar(lv_obj_t* parent, const BilingualText& title, std::function<void()> on_back,
                       const BilingualText& back_label, Size bar_size) {
  const bool has_back = static_cast<bool>(on_back);
  const bool has_title = !title.primary.empty();
  lv_obj_t* bar = internal::make_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), size(bar_size));
  add_bottom_line(bar);
  lv_obj_set_style_pad_left(bar, has_back ? kBackPadLeft : inset(Inset::screen), 0);
  lv_obj_set_style_pad_right(bar, inset(Inset::screen), 0);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, gap(Gap::tight), 0);
  tags::tag(bar, tags::Kind::widget);

  if (has_back) {
    lv_obj_t* back = make_back_target(bar, std::move(on_back));
    if (has_title || back_label.primary.empty()) {
      lv_obj_set_size(back, kBackTargetPx, kBackTargetPx);
      internal::make_chevron(back, true, kChevronPx, kColorLabel);
    } else {
      // Back without a title: the chevron and the back's words, 48 px tall.
      lv_obj_set_height(back, kBackTargetPx);
      lv_obj_set_style_pad_left(back, kLabelBackPadLeft, 0);
      lv_obj_set_style_pad_right(back, kLabelBackPadRight, 0);
      lv_obj_set_style_pad_column(back, gap(Gap::tight), 0);
      internal::make_chevron(back, true, kChevronPx, kColorLabel);
      lv_obj_t* words = make_bilingual_label(back, BilingualText{back_label.primary, {}}, Role::button);
      internal::fit_bilingual_to_text(words);
    }
  }
  if (has_title) {
    lv_obj_t* title_text = make_bilingual_label(bar, BilingualText{title.primary, {}}, Role::item);
    lv_obj_set_width(title_text, 0);
    lv_obj_set_flex_grow(title_text, 1);
  }
  return bar;
}

}  // namespace ui_kit
