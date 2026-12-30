// open_session_screen, update_session_screen: see session/ui/session_screen.h.
#include "session/ui/session_screen.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "exercises/ui/muscle_icon.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"

namespace session::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

struct RowParts {
  lv_obj_t* row = nullptr;
  lv_obj_t* name = nullptr;
  lv_obj_t* marks = nullptr;
};

struct ScreenState {
  SessionView view;  // the one on show: the widgets' callbacks are read from it
  lv_obj_t* bar = nullptr;
  lv_obj_t* variants = nullptr;
  std::vector<std::string> shown_tags;
  int32_t shown_variant = -1;  // the segment the tags show as picked
  ui_kit::SidePanes panes{};
  std::vector<RowParts> rows;
  std::string rows_key;
  int32_t shown_selected = -1;
  lv_obj_t* title = nullptr;
  lv_obj_t* set_label = nullptr;
  lv_obj_t* marks = nullptr;
  lv_obj_t* dumbbell_label = nullptr;  // WEIGHT as a button, and as plain words
  lv_obj_t* weight_label = nullptr;
  lv_obj_t* weight = nullptr;
  lv_obj_t* reps = nullptr;
  lv_obj_t* rest = nullptr;
  lv_obj_t* rest_time = nullptr;
  lv_obj_t* add_minute = nullptr;
  lv_obj_t* rest_line = nullptr;
  lv_obj_t* error = nullptr;
  lv_obj_t* split = nullptr;
  lv_obj_t* media_slot = nullptr;
  bool is_menu_open = false;
};

using Action = std::function<void()> SessionView::*;

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// A widget's callback: the view's of now. A copy is called, as the call may change the view or delete the screen.
std::function<void()> forward(const std::shared_ptr<ScreenState>& state, Action action) {
  return [weak = std::weak_ptr<ScreenState>(state), action] {
    const std::shared_ptr<ScreenState> held = weak.lock();
    if (!held) return;
    const std::function<void()> call = held->view.*action;
    if (call) call();
  };
}

std::function<void(int32_t)> forward_index(const std::shared_ptr<ScreenState>& state,
                                           std::function<void(int32_t)> SessionView::*action, int32_t index) {
  return [weak = std::weak_ptr<ScreenState>(state), action, index](int32_t) {
    const std::shared_ptr<ScreenState> held = weak.lock();
    if (!held) return;
    const std::function<void(int32_t)> call = held->view.*action;
    if (call) call(index);
  };
}

// What a row is made of; its looks (selection, marks, tones) change in place.
std::string make_rows_key(const SessionView& view) {
  std::string key;
  for (const SessionRow& row : view.rows) {
    key += row.name + '\n' + row.tag + '\n';
    for (const auto group : row.primary) key += static_cast<char>('a' + static_cast<int>(group));
    key += '/';
    for (const auto group : row.secondary) key += static_cast<char>('a' + static_cast<int>(group));
    key += '\n';
  }
  return key;
}

void build_variants(const std::shared_ptr<ScreenState>& state) {
  // Later, not at once: a variant's own tap may be what asked for this.
  if (state->variants != nullptr) {
    set_shown(state->variants, false);
    lv_obj_delete_async(state->variants);
  }
  state->variants = nullptr;
  state->shown_tags = state->view.variant_tags;
  state->shown_variant = state->view.variant_index;
  if (state->shown_tags.empty()) return;
  std::vector<ui_kit::BilingualText> items;
  for (const std::string& tag : state->shown_tags) items.push_back({tag, {}});
  state->variants = ui_kit::make_segmented(
      state->bar, items, state->view.variant_index,
      [weak = std::weak_ptr<ScreenState>(state)](int32_t index) {
        const std::shared_ptr<ScreenState> held = weak.lock();
        if (!held) return;
        held->shown_variant = index;
        const std::function<void(int32_t)> call = held->view.on_variant;
        if (call) call(index);
      },
      {}, true);
  ui_kit::place_in_bar(state->variants, ui_kit::BarPlace::end);
}

// The tags take no tap while LOG is busy, and look it.
void update_variants(ScreenState& state) {
  if (state.variants != nullptr) ui_kit::set_segmented_enabled(state.variants, state.view.can_switch_variant);
}

// The rows share the list's height, between 48 and 56 px; more than fit are 56 and the list scrolls.
void build_rows(const std::shared_ptr<ScreenState>& state) {
  lv_obj_t* list = state->panes.list;
  lv_obj_clean(list);
  state->rows.clear();
  lv_obj_update_layout(list);
  const int32_t room = lv_obj_get_content_height(list);
  const auto count = static_cast<int32_t>(state->view.rows.size());
  if (count == 0) return;
  const int32_t least = ui_kit::size(Size::touch);
  const int32_t most = ui_kit::size(Size::row);
  const int32_t height = count * least <= room ? std::clamp(room / count, least, most) : most;
  for (int32_t index = 0; index < count; ++index) {
    const SessionRow& shown = state->view.rows[static_cast<size_t>(index)];
    RowParts parts;
    parts.row = ui_kit::add_side_row(list, height, [call = forward_index(state, &SessionView::on_row, index)] {
      call(0);
    });
    exercises::make_muscle_icon(parts.row, shown.primary, shown.secondary, exercises::BodyView::automatic,
                                ui_kit::size(Size::figure_row));
    lv_obj_t* words = ui_kit::stack(parts.row, Gap::paragraph);
    lv_obj_set_width(words, 0);
    lv_obj_set_flex_grow(words, 1);
    lv_obj_set_height(words, LV_SIZE_CONTENT);
    parts.name = ui_kit::text_cut(words, Role::body, shown.name);
    lv_obj_t* under = ui_kit::line(words, Gap::in_line);
    lv_obj_set_width(under, LV_PCT(100));
    lv_obj_set_height(under, ui_kit::line_box(Role::label));
    if (!shown.tag.empty()) ui_kit::text(under, Role::label, shown.tag);
    parts.marks = ui_kit::make_progress_marks(under, shown.marks, false);
    state->rows.push_back(parts);
  }
}

void update_rows(ScreenState& state) {
  int32_t selected = -1;
  for (size_t index = 0; index < state.rows.size(); ++index) {
    const SessionRow& shown = state.view.rows[index];
    const RowParts& parts = state.rows[index];
    ui_kit::set_side_row_selected(parts.row, shown.is_selected);
    ui_kit::set_tone(parts.name, shown.is_selected || shown.is_complete ? Tone::normal : Tone::quiet);
    ui_kit::update_progress_marks(parts.marks, shown.marks);
    if (shown.is_selected) selected = static_cast<int32_t>(index);
  }
  if (selected >= 0 && selected != state.shown_selected) {
    lv_obj_update_layout(state.panes.list);
    lv_obj_scroll_to_view(state.rows[static_cast<size_t>(selected)].row, LV_ANIM_OFF);
  }
  state.shown_selected = selected;
}

void open_set_menu(const std::shared_ptr<ScreenState>& state) {
  const std::function<void()> opened = state->view.on_menu;
  if (opened) opened();
  state->is_menu_open = true;
  const SessionForm& form = state->view.form;
  ui_kit::update_split_button(state->split, form.log_label, form.is_log_enabled, true);
  const std::array<ui_kit::MenuItem, 1> items{ui_kit::MenuItem{.text = form.undo_label,
                                                               .detail = form.undo_detail,
                                                               .icon = ui_kit::kIconUndo,
                                                               .is_enabled = form.can_undo,
                                                               .on_tap = forward(state, &SessionView::on_undo)}};
  ui_kit::open_menu(state->split, items, [weak = std::weak_ptr<ScreenState>(state)] {
    const std::shared_ptr<ScreenState> held = weak.lock();
    if (!held) return;
    held->is_menu_open = false;
    const SessionForm& now = held->view.form;
    ui_kit::update_split_button(held->split, now.log_label, now.is_log_enabled, false);
  }, state->add_minute);
}

// A row of the form's grid: the field's name at the left, its stepper at the right.
lv_obj_t* add_field_row(lv_obj_t* form) {
  lv_obj_t* row = ui_kit::line(form, Gap::in_line);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::set_gap_before(row, Gap::tight);
  return row;
}

void grow_in_row(lv_obj_t* obj) {
  lv_obj_set_width(obj, 0);
  lv_obj_set_flex_grow(obj, 1);
}

void build_form(const std::shared_ptr<ScreenState>& state) {
  const SessionForm& form = state->view.form;
  lv_obj_t* column = state->panes.main;
  ui_kit::set_inset_sides(column, ui_kit::Inset::screen);
  ui_kit::set_edges(column, Gap::columns, Gap::columns);
  // Two groups: the exercise and its values at the top; the rest and the button at the foot.
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* main = ui_kit::stack(column, Gap::paragraph);
  lv_obj_set_height(main, LV_SIZE_CONTENT);
  lv_obj_t* foot = ui_kit::stack(column, Gap::paragraph);
  lv_obj_set_height(foot, LV_SIZE_CONTENT);

  state->title = ui_kit::paragraph(main, Role::title, "");
  lv_obj_add_flag(state->title, ui_kit::kSlTextFlag);

  lv_obj_t* set_line = ui_kit::line(main, Gap::under_header);
  lv_obj_set_width(set_line, LV_PCT(100));
  lv_obj_set_height(set_line, LV_SIZE_CONTENT);
  state->set_label = ui_kit::text(set_line, Role::label, form.set_label, Tone::accent);
  state->marks = ui_kit::make_progress_marks(set_line, form.marks, true);
  grow_in_row(ui_kit::stack(set_line, Gap::paragraph));
  ui_kit::make_glyph_button(set_line, ui_kit::kIconHowTo, forward(state, &SessionView::on_how_to));

  lv_obj_t* weight_row = add_field_row(main);
  state->dumbbell_label = ui_kit::make_label_button(weight_row, form.weight_label, ui_kit::kIconDumbbell,
                                                    forward(state, &SessionView::on_dumbbell));
  state->weight_label = ui_kit::make_label_button(weight_row, form.weight_label, nullptr, {});
  state->weight = ui_kit::make_stepper(weight_row, {.value = form.weight,
                                                    .unit = form.unit,
                                                    .on_less = forward(state, &SessionView::on_less_weight),
                                                    .on_more = forward(state, &SessionView::on_more_weight)});
  lv_obj_t* reps_row = add_field_row(main);
  ui_kit::make_label_button(reps_row, form.reps_label, nullptr, {});
  state->reps = ui_kit::make_stepper(reps_row, {.value = form.reps,
                                                .unit = {},
                                                .on_less = forward(state, &SessionView::on_less_reps),
                                                .on_more = forward(state, &SessionView::on_more_reps)});

  state->rest = ui_kit::stack(foot, Gap::in_group);
  lv_obj_set_height(state->rest, LV_SIZE_CONTENT);
  lv_obj_t* readout = ui_kit::line(state->rest, Gap::under_header);
  lv_obj_set_width(readout, LV_PCT(100));
  lv_obj_set_height(readout, ui_kit::line_box(Role::readout));
  state->rest_time = ui_kit::text(readout, Role::readout, state->view.rest.time);
  grow_in_row(state->rest_time);
  state->add_minute = ui_kit::make_compact_button(readout, state->view.rest.add_minute_label,
                                                  forward(state, &SessionView::on_add_minute));
  state->rest_line = ui_kit::make_progress_line(state->rest);

  state->error = ui_kit::paragraph(foot, Role::body, "", Tone::warn);
  ui_kit::set_gap_before(state->error, Gap::in_group);

  state->split = ui_kit::make_split_button(foot, form.log_label, forward(state, &SessionView::on_log),
                                           [weak = std::weak_ptr<ScreenState>(state)] {
                                             if (const std::shared_ptr<ScreenState> held = weak.lock()) {
                                               open_set_menu(held);
                                             }
                                           });
}

// WEIGHT (KG) beside its stepper (owner 2026-12-29): the words wrap at their space where one line would reach it.
void fit_weight_label(ScreenState& state) {
  lv_obj_update_layout(state.panes.main);
  lv_obj_t* row = lv_obj_get_parent(state.weight);
  const int32_t room =
      lv_obj_get_content_width(row) - lv_obj_get_width(state.weight) - lv_obj_get_style_pad_column(row, 0);
  ui_kit::fit_label_button(state.weight_label, room);
  ui_kit::fit_label_button(state.dumbbell_label, room);
}

// The title takes what the form has to spare: two lines, one when the rest and an error line are both there.
void update_title(ScreenState& state, int32_t max_lines) {
  lv_obj_update_layout(state.panes.main);
  const int32_t width = lv_obj_get_content_width(state.panes.main);
  ui_kit::set_text(state.title, ui_kit::fit_lines(Role::title, state.view.form.title, width, max_lines));
}

void update_form(ScreenState& state) {
  const SessionForm& form = state.view.form;
  const SessionRest& rest = state.view.rest;
  const bool has_error = form.error.has_value();
  update_title(state, has_error && rest.is_shown ? 1 : 2);
  ui_kit::set_text(state.set_label, form.set_label);
  ui_kit::update_progress_marks(state.marks, form.marks);
  set_shown(state.dumbbell_label, form.has_dumbbell);
  set_shown(state.weight_label, !form.has_dumbbell);
  ui_kit::update_stepper(state.weight, form.weight, form.can_less_weight, form.can_more_weight);
  ui_kit::update_stepper(state.reps, form.reps, form.can_less_reps, form.can_more_reps);

  set_shown(state.rest, rest.is_shown);
  ui_kit::set_text(state.rest_time, rest.time);
  ui_kit::set_tone(state.rest_time, rest.is_over ? Tone::accent : Tone::normal);
  set_shown(state.add_minute, !rest.is_over);
  ui_kit::set_progress_line(state.rest_line, rest.permille);

  set_shown(state.error, has_error);
  ui_kit::set_text(state.error, form.error.value_or(""));
  // Under a title of two lines the form is full: the button comes closer to what is above it.
  lv_obj_update_layout(state.panes.main);
  const bool is_tall = lv_obj_get_height(state.title) > ui_kit::line_box(Role::title);
  ui_kit::set_gap_before(state.split, is_tall || has_error ? Gap::in_group : Gap::columns);
  ui_kit::update_split_button(state.split, form.log_label, form.is_log_enabled, state.is_menu_open);
}

void show(const std::shared_ptr<ScreenState>& state) {
  // The tags again also when the view is back on another variant than the one tapped (a refused switch).
  if (state->view.variant_tags != state->shown_tags || state->view.variant_index != state->shown_variant) {
    build_variants(state);
  }
  update_variants(*state);
  std::string key = make_rows_key(state->view);
  if (key != state->rows_key || state->view.rows.size() != state->rows.size()) {
    state->rows_key = std::move(key);
    state->shown_selected = -1;
    build_rows(state);
  }
  update_rows(*state);
  update_form(*state);
}

}  // namespace

lv_obj_t* open_session_screen(const SessionView& view) {
  lv_obj_t* screen = ui_kit::make_screen();
  auto state = std::make_shared<ScreenState>();
  state->view = view;
  auto* owner = new std::shared_ptr<ScreenState>(state);
  lv_obj_set_user_data(screen, owner);  // update_session_screen's; freed with the screen
  lv_obj_add_event_cb(
      screen,
      [](lv_event_t* event) { delete static_cast<std::shared_ptr<ScreenState>*>(lv_event_get_user_data(event)); },
      LV_EVENT_DELETE, owner);

  lv_obj_t* page = ui_kit::stack(screen, Gap::paragraph);
  lv_obj_set_height(page, LV_PCT(100));
  state->bar = ui_kit::make_nav_bar(page, {}, forward(state, &SessionView::on_home), {view.home_label, {}},
                                    Size::session_bar);
  lv_obj_t* body = ui_kit::stack(page, Gap::paragraph);
  lv_obj_set_height(body, 0);
  lv_obj_set_flex_grow(body, 1);
  state->panes = ui_kit::make_side_panes(body);
  // The media bar's line, and under it its strip (get_media_slot).
  lv_obj_t* media = ui_kit::stack(page, Gap::paragraph);
  lv_obj_set_height(media, ui_kit::size(Size::row));
  ui_kit::separator(media);
  state->media_slot = ui_kit::make_slot(media);

  lv_obj_update_layout(screen);
  build_form(state);
  fit_weight_label(*state);
  show(state);
  lv_screen_load(screen);
  return screen;
}

lv_obj_t* get_media_slot(lv_obj_t* screen) {
  const auto* owner = static_cast<std::shared_ptr<ScreenState>*>(lv_obj_get_user_data(screen));
  return owner != nullptr ? (*owner)->media_slot : nullptr;
}

void update_session_screen(lv_obj_t* screen, const SessionView& view) {
  const auto* owner = static_cast<std::shared_ptr<ScreenState>*>(lv_obj_get_user_data(screen));
  if (owner == nullptr) return;
  const std::shared_ptr<ScreenState> state = *owner;  // kept while it is shown
  state->view = view;
  show(state);
}

}  // namespace session::ui
