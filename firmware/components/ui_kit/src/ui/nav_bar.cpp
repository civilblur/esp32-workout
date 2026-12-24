// make_status_line and make_nav_bar: the status bar (the clock at the left, a status word at the right, a line under
// it) and the page header (back, title, a line under it).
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

}  // namespace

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
