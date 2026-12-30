// fill_settings, update_settings: see settings/ui/settings_page.h.
#include "settings/ui/settings_page.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ui_kit/layout_tags.h"

namespace settings::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

// What update_settings changes, in the view's order; owned by the list.
struct ListParts {
  std::vector<lv_obj_t*> controls;  // per row: the stepper, the link's value label, or the segmented control
  std::vector<lv_obj_t*> notices;   // per section
};

lv_obj_t* get_list(lv_obj_t* content) { return lv_obj_get_child(content, 0); }

// As wide as its text, at most half the row (label → its value box → the row).
void set_link_value(lv_obj_t* label, const std::string& value) {
  lv_obj_t* row = lv_obj_get_parent(lv_obj_get_parent(label));
  lv_obj_update_layout(row);
  const int32_t fitted = ui_kit::text_width(Role::body, value) + 1;  // a pixel to spare: cut only when too long
  const int32_t width = std::min(fitted, lv_obj_get_width(row) / 2);
  lv_obj_set_width(label, width);
  ui_kit::set_text(label, value);
}

lv_obj_t* add_row(lv_obj_t* list, const SettingsRow& row) {
  const bool is_link = row.kind == RowKind::link;
  lv_obj_t* item = ui_kit::add_list_row(list, {row.label, {}}, {}, is_link, row.on_tap);
  // The name in body, not a list row's item title (DESIGN-LANGUAGE "Settings rows").
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(item), Role::body, row.label);
  lv_obj_set_width(name, LV_PCT(100));  // the title's room, as a list row's own title takes it
  // To the layout check every row is its whole box, tappable or not: the sections stand equally far apart.
  ui_kit::tags::tag(item, ui_kit::tags::get_tag(item)->kind).is_whole = true;
  lv_obj_t* value = ui_kit::add_row_value(item);
  switch (row.kind) {
    case RowKind::stepper:
      return ui_kit::make_stepper(value, {.value = row.value,
                                          .unit = {},
                                          .can_less = row.can_less,
                                          .can_more = row.can_more,
                                          .on_less = row.on_less,
                                          .on_more = row.on_more,
                                          .is_wide = true,
                                          .value_role = Role::body});
    case RowKind::segmented: {
      lv_obj_set_height(value, ui_kit::size(Size::touch));  // the segments are touched over it
      std::vector<ui_kit::BilingualText> options;
      for (const std::string& option : row.options) options.push_back({option, {}});
      lv_obj_t* segmented = ui_kit::make_segmented(value, options, row.selected, row.on_select, {}, true);
      if (row.is_figures) ui_kit::set_segmented_figures(segmented);
      return segmented;
    }
    case RowKind::link:
      break;
  }
  // Cut when too long: the Wi-Fi row's value is a network's name, shown as given.
  lv_obj_t* label = ui_kit::text_cut(value, Role::body, row.value, row.is_value_warn ? Tone::warn : Tone::quiet);
  set_link_value(label, row.value);
  return label;
}

void show_notice(lv_obj_t* label, const std::string& notice) {
  if (notice.empty()) {
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  ui_kit::set_text(label, notice);
  lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace

namespace {

// The sections into a scrolling list; the parts update_list changes are kept on it, freed with it.
void fill_list(lv_obj_t* list, const SettingsView& view) {
  auto* parts = new ListParts;
  lv_obj_set_user_data(list, parts);
  lv_obj_add_event_cb(
      list, [](lv_event_t* e) { delete static_cast<ListParts*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, parts);

  for (const SettingsSection& section : view.sections) {
    // A section of one kind needs no label (a group with one section, the Media group's last).
    lv_obj_t* first = nullptr;
    if (!section.label.empty()) first = ui_kit::make_section_header(list, {section.label, {}});
    lv_obj_t* rows = ui_kit::make_grouped_list(list);
    if (first == nullptr) first = rows;
    if (!parts->notices.empty()) ui_kit::set_gap_before(first, Gap::between_groups);
    for (const SettingsRow& row : section.rows) parts->controls.push_back(add_row(rows, row));
    lv_obj_t* notice = ui_kit::text(list, Role::body, {}, Tone::warn);
    ui_kit::set_gap_before(notice, Gap::tight);
    show_notice(notice, section.notice);
    parts->notices.push_back(notice);
  }
}

void update_list(lv_obj_t* list, const SettingsView& view) {
  const auto& parts = *static_cast<ListParts*>(lv_obj_get_user_data(list));
  size_t index = 0;
  for (size_t at = 0; at < view.sections.size(); ++at) {
    for (const SettingsRow& row : view.sections[at].rows) {
      lv_obj_t* control = parts.controls[index++];
      if (row.kind == RowKind::stepper) ui_kit::update_stepper(control, row.value, row.can_less, row.can_more);
      if (row.kind == RowKind::link) {
        set_link_value(control, row.value);
        ui_kit::set_tone(control, row.is_value_warn ? Tone::warn : Tone::quiet);
      }
    }
    show_notice(parts.notices[at], view.sections[at].notice);
  }
}

}  // namespace

void fill_settings(lv_obj_t* content, const SettingsView& view) {
  // The list spans the screen, so its thumb is at the screen's edge and its own sides are the only inset.
  lv_obj_set_style_pad_left(content, 0, 0);
  lv_obj_set_style_pad_right(content, 0, 0);
  lv_obj_set_style_pad_top(content, 0, 0);
  lv_obj_t* list = ui_kit::make_scroll_column(content);
  ui_kit::set_edges(list, Gap::under_header, Gap::between_groups);
  lv_obj_set_height(list, 0);
  lv_obj_set_flex_grow(list, 1);
  fill_list(list, view);
}

void update_settings(lv_obj_t* content, const SettingsView& view) { update_list(get_list(content), view); }

int32_t get_settings_scroll(lv_obj_t* content) { return lv_obj_get_scroll_y(get_list(content)); }

void set_settings_scroll(lv_obj_t* content, int32_t scroll_y) {
  lv_obj_update_layout(content);
  lv_obj_scroll_to_y(get_list(content), scroll_y, LV_ANIM_OFF);
}

ui_kit::Page open_settings_group(const SettingsView& view, std::function<void()> on_back, const std::string& back) {
  const ui_kit::Page page = ui_kit::make_page({view.title, {}}, std::move(on_back), {back, {}});
  fill_list(page.column, view);
  lv_screen_load(page.screen);
  return page;
}

void update_settings_group(lv_obj_t* column, const SettingsView& view) { update_list(column, view); }

}  // namespace settings::ui
