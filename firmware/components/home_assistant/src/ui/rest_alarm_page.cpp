// The Rest alarm on Home Assistant page: see home_assistant/ui/rest_alarm_page.h.
#include "home_assistant/ui/rest_alarm_page.h"

#include <utility>
#include <vector>

#include "ui_kit/widgets.h"

namespace home_assistant {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// A button as wide as its words.
lv_obj_t* add_word_button(lv_obj_t* parent, const std::string& words, ui_kit::ButtonStyle style,
                          std::function<void()> on_tap) {
  lv_obj_t* button = ui_kit::make_button(parent, {words, {}}, style, std::move(on_tap));
  const int32_t sides = 2 * (ui_kit::gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_width(button, ui_kit::text_width(Role::button, words) + sides);
  return button;
}

// A body line under the part before it, 12 px down (the mockup's gap); names in it may be cut.
lv_obj_t* add_line(lv_obj_t* column, const std::string& text, Tone tone, bool has_names = false) {
  lv_obj_t* line = ui_kit::paragraph(column, Role::body, text, tone);
  if (has_names) lv_obj_add_flag(line, ui_kit::kSlTextFlag);
  if (lv_obj_get_index(line) > 0) ui_kit::set_gap_before(line, Gap::under_header);
  return line;
}

void fill_column(lv_obj_t* column, const RestAlarmView& view) {
  if (!view.not_saved.empty()) add_line(column, view.not_saved, Tone::warn);
  if (!view.log_in_line.empty()) {
    lv_obj_t* log_in = ui_kit::stack(column, Gap::in_group);
    lv_obj_set_height(log_in, LV_SIZE_CONTENT);
    ui_kit::paragraph(log_in, Role::body, view.log_in_line);
    add_word_button(log_in, view.log_in_action, ui_kit::ButtonStyle::filled, view.on_log_in);
    if (lv_obj_get_index(log_in) > 0) ui_kit::set_gap_before(log_in, Gap::under_header);
  }
  if (!view.cant_reach.empty()) add_line(column, view.cant_reach, Tone::warn);

  std::vector<ui_kit::BilingualText> items;
  for (const std::string& choice : view.choices) items.push_back({choice, {}});
  lv_obj_t* choices = ui_kit::make_segmented(column, items, view.selected, view.on_choice);
  if (lv_obj_get_index(choices) > 0) ui_kit::set_gap_before(choices, Gap::under_header);

  if (view.has_notify_row) {
    lv_obj_t* list = ui_kit::make_grouped_list(column);
    ui_kit::set_gap_before(list, Gap::under_header);
    ui_kit::add_list_row(list, {view.notify_label, {}}, view.notify_value, true, view.on_notify);
  }
  if (view.has_speaker_row) {
    lv_obj_t* list = ui_kit::make_grouped_list(column);
    ui_kit::set_gap_before(list, Gap::under_header);
    ui_kit::add_list_row(list, {view.speaker_label, {}}, view.speaker_value, true, view.on_speaker);
  }

  add_line(column, view.line, view.is_line_warn ? Tone::warn : Tone::quiet, !view.is_line_warn);
  if (!view.pick_action.empty()) {
    lv_obj_t* pick = add_word_button(column, view.pick_action, ui_kit::ButtonStyle::plain, view.on_pick);
    ui_kit::set_gap_before(pick, Gap::under_header);
  }
  if (view.has_message) {
    lv_obj_t* message = ui_kit::stack(column, Gap::tight);
    lv_obj_set_height(message, LV_SIZE_CONTENT);
    ui_kit::text(message, Role::label, view.message_label, Tone::quiet);
    lv_obj_add_flag(ui_kit::paragraph(message, Role::body, view.message, Tone::quiet), ui_kit::kSlTextFlag);
  }
  if (view.has_test) {
    // STOP TEST in the accent: something plays now (RestAlarm.dc.html). The page is drawn again for each state, so the
    // finger on STOP TEST never presses the SEND TEST that comes back.
    lv_obj_t* test = add_word_button(column, view.test_action,
                                     view.is_test_stop ? ui_kit::ButtonStyle::filled : ui_kit::ButtonStyle::plain,
                                     view.on_test);
    ui_kit::set_gap_before(test, Gap::under_header);
    if (view.is_test_busy) ui_kit::set_button_enabled(test, false);
    if (!view.test_result.empty()) add_line(column, view.test_result, view.is_test_result_warn ? Tone::warn : Tone::quiet);
  }
}

}  // namespace

RestAlarmPage open_rest_alarm_page(const RestAlarmView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  const RestAlarmPage page{.screen = made.screen, .column = made.column};
  fill_column(page.column, view);
  lv_screen_load(page.screen);
  return page;
}

void fill_rest_alarm_page(const RestAlarmPage& page, const RestAlarmView& view) {
  const int32_t scroll = lv_obj_get_scroll_y(page.column);
  lv_obj_clean(page.column);
  fill_column(page.column, view);
  lv_obj_update_layout(page.screen);
  lv_obj_scroll_to_y(page.column, scroll, LV_ANIM_OFF);
}

}  // namespace home_assistant
