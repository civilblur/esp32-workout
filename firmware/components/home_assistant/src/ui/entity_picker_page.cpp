// open_entity_picker: see home_assistant/ui/entity_picker_page.h. EntityPicker.dc.html: the header (the title, ×), the
// search field (CLEAR while it holds text), the segments (ALL first; sideways scrolling), the pinned None row, then
// the rows (name, entity id, state where the spec shows states, the check on the chosen one) or a notice in their
// place (Loading…, Nothing matches, Can't reach Home Assistant or Too many to list with TRY AGAIN, Log in to
// Home Assistant first with LOG IN); at most kPickerRowsMax rows, then Search to see more. The keyboard docks across
// the screen's bottom (ui_kit::open_search_layer).
#include "home_assistant/ui/entity_picker_page.h"

#include <algorithm>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "copy/copy.h"
#include "home_assistant/ui/entity_picker_view.h"
#include "ui_kit/widgets.h"

namespace home_assistant {
namespace {

std::string get_words(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// What the layer holds, for its life: owned by the layer's object (freed with it), seen by jobs through weak_ptr.
struct PickerState {
  EntityPickerPorts ports;
  PickerSpec spec;
  PickerEntry entry;
  std::function<void(std::optional<EntityOption>)> on_pick;
  // spec.is_multi: the entities ticked, in their order (entry.ticked_ids follows), and who hears the list once, when
  // the layer closes and it differs from the one it opened with (code review 2026-12-29: one record, not one per tick).
  std::vector<EntityOption> ticked = {};
  std::vector<std::string> opened_ids = {};
  std::function<void(std::vector<EntityOption>)> on_change = {};
  bool is_saved = false;
  bool keeps_scroll = false;  // the next render_rows keeps the rows where they are (a tick, not a new list)
  ui_kit::SearchLayer layer;
  uint32_t fetch_count = 0;            // an answer to an older fetch is dropped
  std::vector<std::string> segments;   // the segments the control shows now
  size_t shown_segment = 0;            // the one it shows chosen
  bool is_scrolled_to_selected = false;  // the first rows opened at the chosen one
  bool is_closed = false;
};

using StateRef = std::weak_ptr<PickerState>;

void render(const std::shared_ptr<PickerState>& state);
void fetch(const std::shared_ptr<PickerState>& state);

// `then` with the state, from the main loop, if the layer is still open.
void post(const StateRef& weak, std::function<void(const std::shared_ptr<PickerState>&)> then) {
  const std::shared_ptr<PickerState> state = weak.lock();
  if (!state) return;
  state->ports.scheduler.post_job([weak, then = std::move(then)] {
    const std::shared_ptr<PickerState> live = weak.lock();
    if (live && !live->is_closed) then(live);
  });
}

// spec.is_multi: on_change once with the ticks, if they changed since the layer opened.
void save(const std::shared_ptr<PickerState>& state) {
  if (!state->spec.is_multi || std::exchange(state->is_saved, true)) return;
  if (state->entry.ticked_ids == state->opened_ids) return;
  const std::function<void(std::vector<EntityOption>)> on_change = state->on_change;
  if (on_change) on_change(state->ticked);
}

void close(const std::shared_ptr<PickerState>& state) {
  state->is_closed = true;
  ui_kit::close_layer(state->layer.layer);
  save(state);
}

// spec.is_multi: the row ticked or unticked (the pinned row: all unticked); the layer stays.
void toggle(const std::shared_ptr<PickerState>& state, std::optional<size_t> option_index) {
  std::vector<EntityOption>& ticked = state->ticked;
  if (!option_index) {
    if (ticked.empty()) return;
    ticked.clear();
  } else {
    if (*option_index >= state->entry.options.size()) return;
    const EntityOption& option = state->entry.options[*option_index];
    const auto held = std::ranges::find(ticked, option.entity_id, &EntityOption::entity_id);
    if (held != ticked.end()) {
      ticked.erase(held);
    } else {
      if (state->spec.max_ticked > 0 && ticked.size() >= state->spec.max_ticked) return;  // dim: no tick
      ticked.push_back(option);
    }
  }
  state->entry.ticked_ids.clear();
  for (const EntityOption& entity : ticked) state->entry.ticked_ids.emplace_back(entity.entity_id);
  state->keeps_scroll = true;
  render(state);  // the ticks and the dim rows at spec.max_ticked follow at once; saved when the layer closes
}

void pick(const StateRef& weak, std::optional<size_t> option_index) {
  post(weak, [option_index](const std::shared_ptr<PickerState>& state) {
    if (state->spec.is_multi) return toggle(state, option_index);
    std::optional<EntityOption> picked;
    if (option_index) {
      if (*option_index >= state->entry.options.size()) return;
      picked = state->entry.options[*option_index];
    }
    const std::function<void(std::optional<EntityOption>)> on_pick = state->on_pick;
    close(state);
    if (on_pick) on_pick(std::move(picked));
  });
}

void render_segments(const std::shared_ptr<PickerState>& state, const EntityPickerView& view) {
  lv_obj_t* holder = state->layer.segments;
  set_shown(holder, !view.segments.empty());
  // Built again only when they change: a tap's own choice is shown already, and the sideways scroll stays.
  if (view.segments == state->segments && view.selected_segment == state->shown_segment) return;
  state->segments = view.segments;
  state->shown_segment = view.selected_segment;
  lv_obj_clean(holder);
  if (view.segments.empty()) return;
  std::vector<ui_kit::BilingualText> items;
  for (const std::string& label : view.segments) items.push_back({label, {}});
  const StateRef weak = state;
  ui_kit::make_segmented(holder, items, static_cast<int32_t>(view.selected_segment),
                         [weak](int32_t index) {
                           if (const std::shared_ptr<PickerState> held = weak.lock()) {
                             held->shown_segment = static_cast<size_t>(index);
                           }
                           post(weak, [index](const std::shared_ptr<PickerState>& live) {
                             live->entry.segment = static_cast<size_t>(index);
                             render(live);
                           });
                         },
                         {}, true, true);  // compact: 8 px beside the words, so five domains fit the row
}

void render_pinned(const std::shared_ptr<PickerState>& state, const EntityPickerView& view) {
  lv_obj_t* holder = state->layer.pinned;
  lv_obj_clean(holder);
  set_shown(holder, !view.pinned_label.empty());
  if (view.pinned_label.empty()) return;
  lv_obj_t* list = ui_kit::make_grouped_list(holder);
  ui_kit::add_choice_row(list, view.pinned_label, view.pinned_detail, {}, view.is_pinned_selected,
                         [weak = StateRef(state)] { pick(weak, std::nullopt); },
                         view.is_multi ? ui_kit::ChoiceMark::box : ui_kit::ChoiceMark::check);
  // At the most: why the rows are dim, where it can't scroll away (UX review 2026-12-29).
  if (!view.full_line.empty()) ui_kit::make_layer_footnote(holder, view.full_line);
}

void render_rows(const std::shared_ptr<PickerState>& state, const EntityPickerView& view) {
  lv_obj_t* holder = state->layer.rows;
  // A tick keeps the rows where they are; a new list starts from its top (a scroll from code leaves the keyboard
  // shown).
  const int32_t kept_y = std::exchange(state->keeps_scroll, false) ? lv_obj_get_scroll_y(holder) : 0;
  lv_obj_clean(holder);
  if (lv_obj_get_scroll_y(holder) != 0) lv_obj_scroll_to_y(holder, 0, LV_ANIM_OFF);
  const StateRef weak = state;
  if (!view.notice.empty()) {
    std::function<void()> on_action;
    if (view.action == EntityPickerView::Action::try_again) {
      on_action = [weak] { post(weak, [](const std::shared_ptr<PickerState>& live) { fetch(live); }); };
    } else if (view.action == EntityPickerView::Action::log_in) {
      on_action = [weak] {
        post(weak, [](const std::shared_ptr<PickerState>& live) {
          const std::function<void()> open_ha_page = live->ports.open_ha_page;
          close(live);
          if (open_ha_page) open_ha_page();
        });
      };
    }
    ui_kit::make_layer_notice(holder, view.notice, view.is_notice_warn ? ui_kit::Tone::warn : ui_kit::Tone::quiet,
                              view.action_text, std::move(on_action));
    return;
  }
  lv_obj_t* list = ui_kit::make_grouped_list(holder);
  lv_obj_t* selected = nullptr;
  for (const PickerRow& row : view.rows) {
    lv_obj_t* made = ui_kit::add_choice_row(list, row.name, row.entity_id, row.state_text, row.is_selected,
                                            [weak, index = row.option_index] { pick(weak, index); },
                                            view.is_multi ? ui_kit::ChoiceMark::box : ui_kit::ChoiceMark::check,
                                            row.is_dim);
    if (row.is_selected && selected == nullptr) selected = made;
  }
  if (!view.more_text.empty()) ui_kit::make_layer_footnote(holder, view.more_text);  // R33: at most kPickerRowsMax
  if (kept_y != 0) {
    lv_obj_update_layout(holder);
    lv_obj_scroll_to_y(holder, kept_y, LV_ANIM_OFF);
    return;
  }
  // The first rows open at the chosen one (NERV OS: a long list shows the choice).
  if (!state->is_scrolled_to_selected) {
    state->is_scrolled_to_selected = true;
    if (selected != nullptr) {
      lv_obj_update_layout(holder);
      lv_obj_scroll_to_view(selected, LV_ANIM_OFF);
    }
  }
}

void render(const std::shared_ptr<PickerState>& state) {
  const EntityPickerView view = make_entity_picker_view(state->spec, state->entry);
  set_shown(state->layer.search, view.has_search);
  render_segments(state, view);
  render_pinned(state, view);
  render_rows(state, view);
}

void fetch(const std::shared_ptr<PickerState>& state) {
  const uint32_t count = ++state->fetch_count;
  state->entry.load = PickerLoad::loading;
  state->entry.options.clear();
  render(state);
  const StateRef weak = state;
  state->ports.source.fetch(state->spec, [weak, count](shared::Result<std::vector<EntityOption>> result) {
    // From the connection's own callback (at once, without a session): applied from a job.
    auto held = std::make_shared<shared::Result<std::vector<EntityOption>>>(std::move(result));
    post(weak, [count, held](const std::shared_ptr<PickerState>& live) {
      if (count != live->fetch_count) return;
      if (*held) {
        live->entry.options = std::move(**held);
        live->entry.load = PickerLoad::loaded;
      } else {
        live->entry.load = to_failed_load(held->error());
      }
      render(live);
    });
  });
}

// The layer's object is deleted. Ticks not saved yet (the screen went away, not ×) are saved from the main loop, never
// inside the delete.
void free_state(lv_event_t* e) {
  auto* held = static_cast<std::shared_ptr<PickerState>*>(lv_event_get_user_data(e));
  const std::shared_ptr<PickerState> state = *held;
  delete held;
  if (state->spec.is_multi && !state->is_saved) {
    state->is_closed = true;
    state->ports.scheduler.post_job([state] { save(state); });
  }
}

void open_layer(const std::shared_ptr<PickerState>& state, lv_obj_t* screen);

}  // namespace

void open_entity_picker(lv_obj_t* screen, const EntityPickerPorts& ports, const PickerSpec& spec,
                        std::optional<std::string> selected_id,
                        std::function<void(std::optional<EntityOption>)> on_pick) {
  auto state = std::make_shared<PickerState>(PickerState{
      .ports = ports, .spec = spec, .entry = {}, .on_pick = std::move(on_pick), .layer = {}, .segments = {}});
  state->spec.is_multi = false;
  state->entry.selected_id = std::move(selected_id);
  open_layer(state, screen);
}

void open_entity_multi_picker(lv_obj_t* screen, const EntityPickerPorts& ports, const PickerSpec& spec,
                              std::vector<EntityOption> ticked,
                              std::function<void(std::vector<EntityOption>)> on_change) {
  auto state = std::make_shared<PickerState>(PickerState{
      .ports = ports, .spec = spec, .entry = {}, .on_pick = {}, .ticked = std::move(ticked),
      .on_change = std::move(on_change), .layer = {}, .segments = {}});
  state->spec.is_multi = true;
  for (const EntityOption& entity : state->ticked) state->entry.ticked_ids.emplace_back(entity.entity_id);
  state->opened_ids = state->entry.ticked_ids;
  open_layer(state, screen);
}

namespace {

void open_layer(const std::shared_ptr<PickerState>& state, lv_obj_t* screen) {
  const EntityPickerView first = make_entity_picker_view(state->spec, state->entry);
  const StateRef weak = state;
  state->layer = ui_kit::open_search_layer(
      screen, {.title = first.title,
               .intro = first.intro,
               .placeholder = first.search_placeholder,
               .clear_words = get_words(copy::CopyId::picker_clear),
               .return_word = get_words(copy::CopyId::done),
               .on_text_changed =
                   [weak](const std::string& text) {
                     post(weak, [text](const std::shared_ptr<PickerState>& live) {
                       live->entry.search_text = text;
                       render(live);
                     });
                   },
               .on_keyboard_shown =
                   [weak](bool is_shown) {
                     post(weak, [is_shown](const std::shared_ptr<PickerState>& live) {
                       live->entry.is_typing = is_shown;
                       if (!is_shown) live->entry.segment = 0;  // back on ALL (UX finding 8)
                       render(live);
                     });
                   },
               // ×: the ticks are saved now (the layer is closed already).
               .on_close =
                   [weak] {
                     if (const std::shared_ptr<PickerState> live = weak.lock()) {
                       live->is_closed = true;
                       save(live);
                     }
                   }});
  lv_obj_add_event_cb(state->layer.layer.root, free_state, LV_EVENT_DELETE,
                      new std::shared_ptr<PickerState>(state));
  fetch(state);
}

}  // namespace

}  // namespace home_assistant
