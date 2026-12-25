// open_routine_edit_page, fill_routine_edit_page: see routines/ui/routine_edit_page.h.
#include <string>
#include <utility>
#include <vector>

#include "exercises/ui/muscle_icon.h"
#include "routines/ui/routine_edit_page.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace routines::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

// To the layout check every row is its whole box, tappable or not.
void use_whole_row(lv_obj_t* row) { ui_kit::tags::tag(row, ui_kit::tags::get_tag(row)->kind).is_whole = true; }

// A block of the page: its parts from the left, gap apart.
lv_obj_t* add_section(lv_obj_t* column) {
  lv_obj_t* section = ui_kit::stack(column, Gap::tight);
  lv_obj_set_height(section, LV_SIZE_CONTENT);
  if (lv_obj_get_index(section) > 0) ui_kit::set_gap_before(section, Gap::between_groups);
  return section;
}

// A button as wide as its icon and words.
lv_obj_t* add_button(lv_obj_t* parent, const std::string& words, const char* icon, std::function<void()> on_tap) {
  lv_obj_t* button =
      ui_kit::make_button(parent, {words, {}}, ui_kit::ButtonStyle::plain, std::move(on_tap), icon);
  lv_obj_set_width(button, LV_SIZE_CONTENT);
  return button;
}

// The smaller button of a row or a section's header: Size::control tall, touched over Size::touch.
lv_obj_t* add_small_button(lv_obj_t* parent, const std::string& words, const char* icon,
                           std::function<void()> on_tap) {
  lv_obj_t* button = add_button(parent, words, icon, std::move(on_tap));
  lv_obj_set_height(button, ui_kit::size(Size::control));
  lv_obj_set_ext_click_area(button, (ui_kit::size(Size::touch) - ui_kit::size(Size::control)) / 2);
  return button;
}

// "Name  Routine B ›". is_own: the value is the user's own text.
void add_info_row(lv_obj_t* list, const std::string& label, const std::string& value, bool is_own,
                  const std::function<void()>& on_tap) {
  lv_obj_t* row = ui_kit::add_list_row(list, {label, {}}, value, true, on_tap);
  if (is_own && !value.empty()) lv_obj_add_flag(lv_obj_get_child(row, 1), ui_kit::kSlTextFlag);
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(row), Role::body, label);
  lv_obj_set_width(name, LV_PCT(100));
  use_whole_row(row);
}

// An exercise or the variant block: the icon, the name, the value, then the chevron or, in reorder mode, the drag
// handle (make_reorderable adds it). A tap on an exercise opens its editor; in reorder mode, and on the block, a row
// takes none.
lv_obj_t* add_entry_row(lv_obj_t* list, const RoutineEditView& view, const EditRow& row) {
  std::function<void()> on_tap;
  if (view.on_exercise && !view.is_reordering && !row.is_variant_block) {
    on_tap = [on_exercise = view.on_exercise, ref = row.ref] { on_exercise(ref); };
  }
  lv_obj_t* item = ui_kit::add_list_row(list, {row.name, {}}, row.value, false, std::move(on_tap));
  lv_obj_t* column = ui_kit::replace_row_title(item);
  // An exercise's name is the user's own: it may be cut.
  lv_obj_t* name = row.is_variant_block ? ui_kit::text(column, Role::item, row.name)
                                        : ui_kit::text_cut(column, Role::item, row.name);
  lv_obj_set_width(name, LV_PCT(100));

  lv_obj_t* figure = nullptr;
  if (row.is_variant_block) {
    figure = ui_kit::icon(item, ui_kit::kIconVariantBlock, Role::item, Tone::quiet);
  } else {
    figure = exercises::make_muscle_icon(item, row.primary, row.secondary, exercises::BodyView::automatic,
                                         ui_kit::size(Size::figure_row));
  }
  lv_obj_move_to_index(figure, 0);

  if (!view.is_reordering) {
    // The block opens nothing: its chevron is there unseen, so the values keep one right edge.
    lv_obj_t* chevron = ui_kit::make_disclosure(item);
    if (row.is_variant_block) lv_obj_set_style_opa(chevron, LV_OPA_TRANSP, 0);
  }
  use_whole_row(item);
  return item;
}

// One list's rows (the main list, or a variant's), added to the grouped list; in reorder mode a drag puts them in
// another order: the drop goes to on_drop as the dragged row's ref and the ref of the row whose place it takes.
void add_entry_rows(lv_obj_t* list, const RoutineEditView& view, const std::vector<EditRow>& rows) {
  std::vector<lv_obj_t*> made;
  for (const EditRow& row : rows) made.push_back(add_entry_row(list, view, row));
  if (!view.is_reordering) return;
  std::vector<EntryRef> refs;
  for (const EditRow& row : rows) refs.push_back(row.ref);
  std::function<void(size_t, size_t)> on_move;
  if (view.on_drop) {
    on_move = [on_drop = view.on_drop, refs = std::move(refs)](size_t from, size_t to) { on_drop(refs[from], refs[to]); };
  }
  ui_kit::make_reorderable(made, std::move(on_move));
}

// "B1  NEXT ............ + ADD TO B1".
void add_variant_row(lv_obj_t* list, const RoutineEditView& view, const EditVariant& variant) {
  lv_obj_t* item = ui_kit::add_list_row(list, {variant.tag, {}}, {}, false, {});
  lv_obj_t* column = ui_kit::replace_row_title(item);
  // To the layout check the title is its whole box, as a name that fills it: the gap to the button is the row's own.
  ui_kit::tags::tag(column, ui_kit::tags::get_tag(column)->kind).is_whole = true;
  lv_obj_t* words = ui_kit::line(column, Gap::columns);
  ui_kit::text(words, Role::item, variant.tag);
  if (!variant.next_word.empty()) ui_kit::text(words, Role::label, variant.next_word, Tone::accent);
  std::function<void()> on_tap;
  if (view.on_add) on_tap = [on_add = view.on_add, block = variant.block] { on_add(block); };
  add_small_button(item, variant.add_label, ui_kit::kIconAdd, std::move(on_tap));
  use_whole_row(item);
}

void add_routine_section(lv_obj_t* column, const RoutineEditView& view) {
  lv_obj_t* section = add_section(column);
  ui_kit::text(section, Role::label, view.routine_section);
  lv_obj_t* list = ui_kit::make_grouped_list(section);
  add_info_row(list, view.name_label, view.name, true, view.on_name);
  // A type that is no built-in one is the user's words too.
  add_info_row(list, view.type_label, view.type, true, view.on_type);
}

void add_exercises_section(lv_obj_t* column, const RoutineEditView& view) {
  lv_obj_t* section = add_section(column);
  lv_obj_t* head = ui_kit::line(section, Gap::columns);
  lv_obj_set_width(head, LV_PCT(100));
  lv_obj_set_height(head, ui_kit::size(Size::control));
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::text(head, Role::label, view.exercises_section);
  // DONE (a check) while on: it leaves the mode.
  lv_obj_t* reorder = add_small_button(head, view.reorder_label,
                                       view.is_reordering ? ui_kit::kIconCheck : ui_kit::kIconSwapVert, view.on_reorder);
  ui_kit::set_button_latched(reorder, view.is_reordering);

  if (!view.rows.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(section);
    add_entry_rows(list, view, view.rows);
  }
  std::function<void()> on_add;
  if (view.on_add) on_add = [add = view.on_add] { add(-1); };
  lv_obj_t* add = add_button(section, view.add_exercise_label, ui_kit::kIconAdd, std::move(on_add));
  ui_kit::set_gap_before(add, Gap::under_header);
}

void add_variants_section(lv_obj_t* column, const RoutineEditView& view) {
  lv_obj_t* section = add_section(column);
  ui_kit::text(section, Role::label, view.variants_section);
  if (!view.variants.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(section);
    for (const EditVariant& variant : view.variants) {
      add_variant_row(list, view, variant);
      add_entry_rows(list, view, variant.rows);
    }
  }
  lv_obj_t* add = add_button(section, view.add_variant_label, ui_kit::kIconAdd, view.on_add_variant);
  ui_kit::set_gap_before(add, Gap::under_header);
}

void fill_column(lv_obj_t* column, const RoutineEditView& view) {
  add_routine_section(column, view);
  add_exercises_section(column, view);
  add_variants_section(column, view);
  if (view.delete_label.empty()) return;
  lv_obj_t* section = add_section(column);
  lv_obj_t* button =
      ui_kit::make_button(section, {view.delete_label, {}}, ui_kit::ButtonStyle::quiet, view.on_delete);
  const int32_t sides = 2 * (ui_kit::gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_width(button, ui_kit::text_width(Role::button, view.delete_label) + sides);
}

}  // namespace

RoutineEditPage open_routine_edit_page(const RoutineEditView& view) {
  const ui_kit::Page made = ui_kit::make_page({}, view.on_back, {view.back_label, {}});
  RoutineEditPage page{.screen = made.screen, .column = made.column};
  page.save_group = ui_kit::make_save_group(made.header, view.unsaved_label, view.save_label, view.on_save);
  // Between the header and the column, so it shows however far the column is scrolled.
  page.notice = ui_kit::stack(page.screen, Gap::paragraph);
  lv_obj_set_height(page.notice, LV_SIZE_CONTENT);
  ui_kit::set_inset_sides(page.notice, ui_kit::Inset::screen);
  ui_kit::set_edges(page.notice, Gap::under_bar, Gap::paragraph);
  ui_kit::paragraph(page.notice, Role::body, view.error, Tone::warn);
  lv_obj_move_to_index(page.notice, lv_obj_get_index(page.column));
  update_routine_edit_header(page, view);
  fill_column(page.column, view);
  lv_screen_load(page.screen);
  return page;
}

void fill_routine_edit_page(const RoutineEditPage& page, const RoutineEditView& view) {
  const int32_t scroll = lv_obj_get_scroll_y(page.column);
  lv_obj_clean(page.column);
  fill_column(page.column, view);
  update_routine_edit_header(page, view);
  lv_obj_update_layout(page.screen);
  lv_obj_scroll_to_y(page.column, scroll, LV_ANIM_OFF);
}

void update_routine_edit_header(const RoutineEditPage& page, const RoutineEditView& view) {
  ui_kit::update_save_group(page.save_group, view.is_dirty, view.can_save);
  if (view.has_failed) {
    lv_obj_remove_flag(page.notice, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(page.notice, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace routines::ui
