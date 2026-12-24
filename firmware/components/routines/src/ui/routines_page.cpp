// fill_routines: see routines/ui/routines_page.h.
#include "routines/ui/routines_page.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "copy/copy.h"
#include "exercises/ui/muscle_icon.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace routines::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

std::string get_word(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

lv_obj_t* get_list(lv_obj_t* content) { return lv_obj_get_child(content, 0); }

// "ROTATION" over "A1 → B1 → A2 → B2", the next one in the accent.
void add_rotation(lv_obj_t* list, const RoutinesView& view) {
  lv_obj_t* block = ui_kit::stack(list, Gap::tight);
  ui_kit::text(block, Role::label, get_word(copy::CopyId::rotation));
  const std::string arrow = " " + get_word(copy::CopyId::rotation_arrow) + " ";
  std::vector<ui_kit::TextPart> parts;
  for (size_t index = 0; index < view.rotation_tags.size(); ++index) {
    if (index > 0) parts.push_back({arrow});
    const bool is_next = static_cast<int32_t>(index) == view.next_tag_index;
    parts.push_back({view.rotation_tags[index], is_next ? Tone::accent : Tone::normal});
  }
  ui_kit::text_line(block, Role::body, parts, ui_kit::TextLineWidth::fill);
}

// The routine's name (cut when too long) and, beside it, "NEXT: B1".
void add_name(lv_obj_t* column, const RoutineRow& row) {
  lv_obj_t* line = ui_kit::line(column, Gap::in_line);
  lv_obj_set_width(line, LV_PCT(100));
  lv_obj_set_height(line, ui_kit::line_box(Role::item));
  lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* name = ui_kit::text_cut(line, Role::item, row.name);
  int32_t tag_width = 0;
  if (!row.next_tag.empty()) {
    lv_obj_t* tag = ui_kit::text(line, Role::label, row.next_tag, Tone::accent);
    lv_obj_update_layout(tag);
    tag_width = lv_obj_get_width(tag) + ui_kit::gap(Gap::in_line);
  }
  lv_obj_update_layout(column);
  const int32_t room = lv_obj_get_content_width(column) - tag_width;
  const int32_t fitted = ui_kit::text_width(Role::item, row.name) + 1;  // a pixel to spare: cut only when too long
  lv_obj_set_width(name, std::min(fitted, room));
}

void add_row(lv_obj_t* rows, const RoutineRow& row, const std::function<void(journal::RecordId)>& on_row) {
  std::function<void()> on_tap;
  if (on_row) on_tap = [on_row, id = row.id] { on_row(id); };
  lv_obj_t* item = ui_kit::add_list_row(rows, {row.name, {}}, {}, true, on_tap);
  // To the layout check every row is its whole box, tappable or not.
  ui_kit::tags::tag(item, ui_kit::tags::get_tag(item)->kind).is_whole = true;

  ui_kit::set_gap_before(lv_obj_get_child(item, -1), Gap::columns);  // the chevron, as the parts before it

  // The title's room holds the figure, the words and LAST DONE: the row takes its height from the words.
  lv_obj_t* parts = ui_kit::line(ui_kit::replace_row_title(item), Gap::columns);
  lv_obj_set_width(parts, LV_PCT(100));
  lv_obj_set_height(parts, LV_SIZE_CONTENT);
  exercises::make_muscle_icon(parts, row.primary, row.secondary, exercises::BodyView::both,
                              ui_kit::size(Size::figure_routine));
  lv_obj_t* words = ui_kit::stack(parts, Gap::tight);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);
  lv_obj_set_height(words, LV_SIZE_CONTENT);

  // LAST DONE and its day, at the right.
  lv_obj_t* last = ui_kit::stack(parts, Gap::tight);
  lv_obj_set_width(last, LV_SIZE_CONTENT);
  lv_obj_set_height(last, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(last, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  ui_kit::text(last, Role::label, get_word(copy::CopyId::last_done));
  ui_kit::text(last, Role::body, row.last_done);

  add_name(words, row);
  // The type may be the user's own words, so it may be cut.
  lv_obj_t* detail = ui_kit::text_cut(words, Role::body, row.detail, Tone::quiet);
  lv_obj_set_width(detail, LV_PCT(100));
}

}  // namespace

void fill_routines(lv_obj_t* content, const RoutinesView& view) {
  // The list spans the screen, so its thumb is at the screen's edge and its own sides are the only inset.
  lv_obj_set_style_pad_left(content, 0, 0);
  lv_obj_set_style_pad_right(content, 0, 0);
  lv_obj_set_style_pad_top(content, 0, 0);
  lv_obj_t* list = ui_kit::make_scroll_column(content);
  ui_kit::set_edges(list, Gap::under_header, Gap::in_group);
  lv_obj_set_height(list, 0);
  lv_obj_set_flex_grow(list, 1);

  if (!view.rotation_tags.empty()) add_rotation(list, view);
  if (!view.rows.empty()) {
    lv_obj_t* rows = ui_kit::make_grouped_list(list);
    if (!view.rotation_tags.empty()) ui_kit::set_gap_before(rows, Gap::under_header);
    for (const RoutineRow& row : view.rows) add_row(rows, row, view.on_row);
  }

  lv_obj_t* foot = ui_kit::line(content, Gap::in_line);
  lv_obj_set_width(foot, LV_PCT(100));
  lv_obj_set_height(foot, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::set_inset_sides(foot, ui_kit::Inset::screen);
  lv_obj_t* add = ui_kit::make_button(foot, {get_word(copy::CopyId::add_routine), {}}, ui_kit::ButtonStyle::plain,
                                      view.on_add, ui_kit::kIconAdd);
  lv_obj_set_width(add, LV_SIZE_CONTENT);
}

int32_t get_routines_scroll(lv_obj_t* content) { return lv_obj_get_scroll_y(get_list(content)); }

void set_routines_scroll(lv_obj_t* content, int32_t scroll_y) {
  lv_obj_update_layout(content);
  lv_obj_scroll_to_y(get_list(content), scroll_y, LV_ANIM_OFF);
}

}  // namespace routines::ui
