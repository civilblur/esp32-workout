// make_nav_bar: back button at the left, title centred.
#include <array>
#include <string>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSideWidth = 124;  // room kept at each side of the title for the back button
constexpr int32_t kChevronHeight = 20;
constexpr int32_t kChevronStroke = 3;
constexpr int32_t kBackPadLeft = kSpace8;  // the chevron's ink starts at Inset::screen

lv_obj_t* make_back_button(lv_obj_t* bar, const BilingualText& label, std::function<void()> on_back) {
  lv_obj_t* back = internal::make_box(bar);
  lv_obj_add_flag(back, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_height(back, LV_PCT(100));
  lv_obj_set_style_min_width(back, size(Size::touch), 0);
  lv_obj_set_style_pad_left(back, kBackPadLeft, 0);
  lv_obj_set_style_pad_right(back, gap(Gap::in_line), 0);
  lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(back, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(back, gap(Gap::tight), 0);
  tags::Tag& tag = tags::tag(back, tags::Kind::container);
  tag.gap = Gap::tight;
  tag.is_column = false;
  lv_obj_set_style_opa(back, LV_OPA_40, LV_STATE_PRESSED);
  internal::make_chevron(back, true, kChevronHeight, kChevronStroke, kColorAccent);
  if (!label.primary.empty()) {
    lv_obj_t* text = make_bilingual_label(back, label, Role::button);
    internal::fit_bilingual_to_text(text);
  }
  internal::set_on_tap(back, std::move(on_back));
  return back;
}

}  // namespace

lv_obj_t* make_back_link(lv_obj_t* parent, const BilingualText& label, std::function<void()> on_back) {
  lv_obj_t* back = make_back_button(parent, label, std::move(on_back));
  lv_obj_remove_flag(back, LV_OBJ_FLAG_FLOATING);  // in the row's flow
  lv_obj_set_height(back, size(Size::touch));
  lv_obj_set_style_pad_left(back, 0, 0);  // the row's own inset puts the chevron's ink at Inset::screen
  lv_obj_set_width(back, LV_SIZE_CONTENT);
  return back;
}

lv_obj_t* make_status_line(lv_obj_t* parent) {
  lv_obj_t* bar = line(parent, Gap::in_line);
  lv_obj_set_size(bar, LV_PCT(100), size(Size::status_bar) + gap(Gap::under_bar));
  set_inset_sides(bar, Inset::screen);
  set_edges(bar, Gap::paragraph, Gap::under_bar);
  return bar;
}

lv_obj_t* add_status_clock(lv_obj_t* status_line, std::string_view clock_text) {
  const std::array<TextPart, 1> parts{TextPart{std::string(clock_text)}};
  lv_obj_t* clock = text_line(status_line, Role::date_line, parts);
  place_in_bar(clock, BarPlace::middle);
  return clock;
}

ClockBar make_clock_bar(lv_obj_t* parent, std::string_view clock_text, const BilingualText& back_label,
                        std::function<void()> on_back) {
  ClockBar clock_bar;
  clock_bar.bar = make_status_line(parent);
  lv_obj_t* back = make_back_link(clock_bar.bar, back_label, std::move(on_back));
  // The status line is shorter than a finger: the touch area reaches Size::touch, as the status bar's own button.
  lv_obj_set_height(back, size(Size::status_bar));
  lv_obj_set_ext_click_area(back, size(Size::touch) - size(Size::status_bar));
  if (!clock_text.empty()) clock_bar.clock = add_status_clock(clock_bar.bar, clock_text);
  return clock_bar;
}

lv_obj_t* make_nav_bar(lv_obj_t* parent, const BilingualText& title, std::function<void()> on_back,
                       const BilingualText& back_label, const char* title_icon) {
  const bool has_back = static_cast<bool>(on_back);
  const bool is_bilingual = !title.secondary.empty() || (has_back && !back_label.secondary.empty());
  lv_obj_t* bar = internal::make_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), is_bilingual ? size(Size::row_two_line) : size(Size::bar));
  lv_obj_set_style_pad_hor(bar, has_back ? kSideWidth : inset(Inset::screen), 0);
  tags::tag(bar, tags::Kind::widget);

  if (title_icon != nullptr) {
    // The icon and the title side by side, centred as one.
    lv_obj_t* holder = line(bar, Gap::icon_text);
    icon(holder, title_icon, Role::title);
    lv_obj_t* title_text = make_bilingual_label(holder, title, Role::title);
    internal::fit_bilingual_to_text(title_text);
    lv_obj_center(holder);
  } else {
    lv_obj_t* title_text = make_bilingual_label(bar, title, Role::title);
    lv_obj_set_style_text_align(title_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(title_text);
  }

  if (has_back) {
    lv_obj_t* back = make_back_button(bar, back_label, std::move(on_back));
    lv_obj_align(back, LV_ALIGN_LEFT_MID, -kSideWidth, 0);
  }
  return bar;
}

}  // namespace ui_kit
