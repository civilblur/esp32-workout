// make_reorderable: rows of a grouped list put in another order by a drag (GLOSSARY "Drag handle", DESIGN-LANGUAGE
// "Reorder by drag"; started from esp32-commute-simple's ui_kit/ui/reorder.cpp). The sums are ui_kit/reorder_plan.h's;
// here only the rows' translate_y and the page's scroll move per frame.
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "ui_kit/icons.h"
#include "ui_kit/reorder_plan.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr lv_state_t kLiftedState = LV_STATE_USER_1;
constexpr int32_t kLiftedOutlinePx = kSpace2;

struct Reorder {
  std::function<void(size_t, size_t)> on_move;
  lv_obj_t* list = nullptr;
  std::shared_ptr<ReorderGuard> guard;  // the list's: one drag at a time among all its groups
  std::vector<lv_obj_t*> rows;     // in their order when the drag began
  std::vector<lv_obj_t*> handles;  // each row's handle glyph
  // A drag: the lifted row, the object the finger pressed (the row or its handle: it scrolls nothing while lifted),
  // where it came from, the slot it would land in, the finger's start, the page and its scroll then.
  lv_obj_t* lifted = nullptr;
  lv_obj_t* pressed = nullptr;
  size_t from = 0;
  size_t slot = 0;
  int32_t press_y = 0;
  lv_obj_t* scroller = nullptr;
  int32_t scroll_start = 0;
  uint32_t step_tick = 0;
  // The rows' layout when the drag began (before the lifted row went to the front), each row's flex top after it did
  // (the base of its translate), and the list's index of the first row then.
  std::vector<ReorderRow> layout;
  std::vector<int32_t> flex_tops;
  std::vector<int32_t> shown_shifts;
  int32_t first_index = 0;
  // Every child of the list when the drag began: the lifted row's going to the front moves the ones after it too (the
  // rows of another group, a variant's header), so each is held where it was by its own translate.
  std::vector<lv_obj_t*> others;
  bool is_settling = false;
  bool is_settle_cancelled = false;
};

// Each list's guard, shared by its groups' Reorders while the list lives (on_list_deleted forgets it).
std::map<const lv_obj_t*, std::weak_ptr<ReorderGuard>>& get_guards() {
  static std::map<const lv_obj_t*, std::weak_ptr<ReorderGuard>> guards;
  return guards;
}

std::shared_ptr<ReorderGuard> get_guard(const lv_obj_t* list) {
  std::weak_ptr<ReorderGuard>& kept = get_guards()[list];
  std::shared_ptr<ReorderGuard> guard = kept.lock();
  if (guard == nullptr) {
    guard = std::make_shared<ReorderGuard>();
    kept = guard;
  }
  return guard;
}

void set_translate_y(void* obj, int32_t value) { lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(obj), value, 0); }

void slide(lv_obj_t* obj, int32_t end, lv_anim_completed_cb_t on_done = nullptr, void* user_data = nullptr) {
  lv_anim_delete(obj, set_translate_y);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, obj);
  lv_anim_set_exec_cb(&anim, set_translate_y);
  lv_anim_set_values(&anim, lv_obj_get_style_translate_y(obj, 0), end);
  lv_anim_set_duration(&anim, kReorderSlideMs);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
  if (on_done != nullptr) {
    lv_anim_set_completed_cb(&anim, on_done);
    lv_anim_set_user_data(&anim, user_data);
  }
  lv_anim_start(&anim);
}

lv_point_t get_finger() {
  lv_point_t point{0, 0};
  lv_indev_t* indev = lv_indev_active();
  if (indev != nullptr) lv_indev_get_point(indev, &point);
  return point;
}

lv_obj_t* find_scroller(lv_obj_t* obj) {
  for (lv_obj_t* parent = lv_obj_get_parent(obj); parent != nullptr; parent = lv_obj_get_parent(parent)) {
    if (lv_obj_has_flag(parent, LV_OBJ_FLAG_SCROLLABLE)) return parent;
  }
  return nullptr;
}

// The others slide to open the gap for the slot (only those whose slide changed are animated).
void show_slot(Reorder& reorder) {
  const std::vector<int32_t> shifts = get_reorder_shifts(reorder.layout, reorder.from, reorder.slot);
  for (size_t i = 0; i < reorder.rows.size(); ++i) {
    if (i == reorder.from || shifts[i] == reorder.shown_shifts[i]) continue;
    slide(reorder.rows[i], reorder.layout[i].top - reorder.flex_tops[i] + shifts[i]);
  }
  reorder.shown_shifts = shifts;
  lv_obj_invalidate(reorder.list);  // the gap's line moves with it (draw_gap)
}

void lift(Reorder& reorder, lv_obj_t* row, lv_obj_t* pressed) {
  const auto found = std::ranges::find(reorder.rows, row);
  if (found == reorder.rows.end() || !reorder.guard->try_start(&reorder)) return;  // held until finish
  reorder.lifted = row;
  reorder.pressed = pressed;
  reorder.from = static_cast<size_t>(found - reorder.rows.begin());
  reorder.slot = reorder.from;
  reorder.press_y = get_finger().y;
  reorder.scroller = find_scroller(reorder.list);
  reorder.scroll_start = reorder.scroller != nullptr ? lv_obj_get_scroll_y(reorder.scroller) : 0;
  reorder.step_tick = lv_tick_get();
  // The page stays scrollable (its thumb shows, the auto-scroll moves it), but this press scrolls nothing: the scroll
  // LVGL looks for starts at the pressed object, and one that doesn't chain stops it (lv_indev_find_scroll_obj).
  lv_obj_remove_flag(pressed, LV_OBJ_FLAG_SCROLL_CHAIN);

  lv_obj_update_layout(reorder.list);
  // Its height held: a list sized to its content would follow the rows' slides (translate counts in its content).
  lv_obj_set_height(reorder.list, lv_obj_get_height(reorder.list));
  reorder.first_index = lv_obj_get_index(reorder.rows.front());
  reorder.layout.clear();
  for (lv_obj_t* each : reorder.rows) reorder.layout.push_back({lv_obj_get_y(each), lv_obj_get_height(each)});
  reorder.others.clear();
  std::vector<int32_t> tops;
  for (uint32_t index = 0; index < lv_obj_get_child_count(reorder.list); ++index) {
    lv_obj_t* child = lv_obj_get_child(reorder.list, static_cast<int32_t>(index));
    reorder.others.push_back(child);
    tops.push_back(lv_obj_get_y(child));
  }
  // Above the others: the last child is drawn last. Every child is held where it was.
  lv_obj_move_foreground(row);
  lv_obj_update_layout(reorder.list);
  for (size_t index = 0; index < reorder.others.size(); ++index) {
    lv_obj_t* child = reorder.others[index];
    lv_obj_set_style_translate_y(child, tops[index] - lv_obj_get_y(child), 0);
  }
  reorder.flex_tops.clear();
  for (size_t i = 0; i < reorder.rows.size(); ++i) {
    reorder.flex_tops.push_back(reorder.layout[i].top - lv_obj_get_style_translate_y(reorder.rows[i], 0));
  }
  reorder.shown_shifts.assign(reorder.rows.size(), 0);
  lv_obj_add_state(row, kLiftedState);
  lv_obj_set_style_text_color(reorder.handles[reorder.from], kColorAccentText, 0);
  lv_obj_invalidate(reorder.list);
}

// The page scrolls by itself near its edges (get_auto_scroll_px); the lifted row then moves along the list under the
// still finger.
void scroll_near_edge(Reorder& reorder, int32_t finger_y) {
  const uint32_t elapsed_ms = lv_tick_elaps(reorder.step_tick);
  reorder.step_tick = lv_tick_get();
  if (reorder.scroller == nullptr) return;
  lv_area_t view;
  lv_area_t list;
  lv_obj_get_coords(reorder.scroller, &view);
  lv_obj_get_coords(reorder.list, &list);
  // The lifted row's own rows, not the whole list: a variant's rows share the list with the other variants'.
  const ReorderRow& last = reorder.layout.back();
  const AutoScrollFrame frame{.view_top = view.y1,
                              .view_bottom = view.y2,
                              .list_top = list.y1 + reorder.layout.front().top,
                              .list_bottom = list.y1 + last.top + last.height - 1};
  const int32_t px = get_auto_scroll_px(finger_y, reorder.press_y, frame, elapsed_ms);
  if (px != 0) lv_obj_scroll_by_bounded(reorder.scroller, 0, -px, LV_ANIM_OFF);
}

void follow(Reorder& reorder) {
  if (reorder.lifted == nullptr || reorder.is_settling) return;
  const int32_t finger_y = get_finger().y;
  scroll_near_edge(reorder, finger_y);
  const int32_t scrolled =
      reorder.scroller != nullptr ? lv_obj_get_scroll_y(reorder.scroller) - reorder.scroll_start : 0;
  const int32_t top = get_lifted_top(reorder.layout, reorder.from, reorder.press_y, finger_y, scrolled);
  lv_anim_delete(reorder.lifted, set_translate_y);
  lv_obj_set_style_translate_y(reorder.lifted, top - reorder.flex_tops[reorder.from], 0);
  const size_t slot = get_reorder_slot(reorder.layout, reorder.from, top);
  if (slot == reorder.slot) return;
  reorder.slot = slot;
  show_slot(reorder);
}

// The drop has settled: the list back to its flex order, the row at its new place, then the move reported (the page
// is usually built again by it, so nothing is touched after).
void finish(Reorder& reorder, bool is_cancelled) {
  lv_obj_t* row = reorder.lifted;
  const std::optional<std::pair<size_t, size_t>> move = get_reorder_move(reorder.from, reorder.slot, is_cancelled);
  const size_t index = move ? move->second : reorder.from;
  reorder.lifted = nullptr;
  reorder.is_settling = false;
  lv_obj_move_to_index(row, reorder.first_index + static_cast<int32_t>(index));
  lv_obj_t* handle = reorder.handles[reorder.from];
  if (move) {
    reorder.rows.erase(reorder.rows.begin() + static_cast<std::ptrdiff_t>(move->first));
    reorder.rows.insert(reorder.rows.begin() + static_cast<std::ptrdiff_t>(move->second), row);
    reorder.handles.erase(reorder.handles.begin() + static_cast<std::ptrdiff_t>(move->first));
    reorder.handles.insert(reorder.handles.begin() + static_cast<std::ptrdiff_t>(move->second), handle);
  }
  for (lv_obj_t* each : reorder.others) {
    lv_anim_delete(each, set_translate_y);
    lv_obj_set_style_translate_y(each, 0, 0);
  }
  reorder.others.clear();
  lv_obj_remove_state(row, kLiftedState);
  lv_obj_set_style_text_color(handle, kColorSecondaryLabel, 0);
  if (reorder.pressed == row) lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_CHAIN);  // a handle never scrolls
  reorder.pressed = nullptr;
  reorder.guard->end(&reorder);
  lv_obj_set_height(reorder.list, LV_SIZE_CONTENT);
  lv_obj_invalidate(reorder.list);
  if (move && reorder.on_move) reorder.on_move(move->first, move->second);
}

void drop(Reorder& reorder, bool is_cancelled) {
  if (reorder.lifted == nullptr || reorder.is_settling) return;
  reorder.is_settling = true;
  if (is_cancelled && reorder.slot != reorder.from) {
    reorder.slot = reorder.from;
    show_slot(reorder);  // the others slide back
  }
  const int32_t target =
      get_reorder_slot_top(reorder.layout, reorder.from, reorder.slot) - reorder.flex_tops[reorder.from];
  reorder.is_settle_cancelled = is_cancelled;
  // A list deleted mid-settle deletes this animation first (on_list_deleted): the callback never runs on a freed one.
  slide(reorder.lifted, target,
        [](lv_anim_t* anim) {
          auto* settled = static_cast<Reorder*>(lv_anim_get_user_data(anim));
          finish(*settled, settled->is_settle_cancelled);
        },
        &reorder);
}

lv_obj_t* get_row(const Reorder& reorder, lv_obj_t* target) {
  for (lv_obj_t* at = target; at != nullptr; at = lv_obj_get_parent(at)) {
    if (std::ranges::find(reorder.rows, at) != reorder.rows.end()) return at;
    if (at == reorder.list) return nullptr;
  }
  return nullptr;
}

// The drag's events, the only ones on_event is added for. The list's LV_EVENT_DELETE frees its Reorder before its rows
// and handles get theirs (lv_obj_tree.c); none of these come after.
constexpr std::array<lv_event_code_t, 6> kDragCodes{LV_EVENT_PRESSED,  LV_EVENT_LONG_PRESSED, LV_EVENT_PRESSING,
                                                    LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST,   LV_EVENT_INDEV_RESET};

void on_event(lv_event_t* event) {
  const lv_event_code_t code = lv_event_get_code(event);
  auto* reorder = static_cast<Reorder*>(lv_event_get_user_data(event));
  auto* target = static_cast<lv_obj_t*>(lv_event_get_current_target(event));
  lv_obj_t* row = get_row(*reorder, target);
  if (row == nullptr) return;
  const bool is_handle = target != row;
  switch (code) {
    case LV_EVENT_PRESSED:
      if (is_handle) lift(*reorder, row, target);  // the handle lifts at once
      break;
    case LV_EVENT_LONG_PRESSED:
      if (!is_handle) lift(*reorder, row, target);  // a long press anywhere on the row too
      break;
    case LV_EVENT_PRESSING:
      if (reorder->lifted == row) follow(*reorder);
      break;
    case LV_EVENT_RELEASED:
      if (reorder->lifted == row) drop(*reorder, false);  // wherever the finger is: the gap shows where it lands
      break;
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_INDEV_RESET:  // lv_indev_reset: the press ends without a release
      if (reorder->lifted == row) drop(*reorder, true);
      break;
    default: break;
  }
}

// While a row is lifted, the gap it would land in reads as an empty ruled row: the line under it, and over it when the
// lifted row took the list's top line away. Drawn under the rows, so it shows only where none is.
void draw_gap(lv_event_t* event) {
  const auto* reorder = static_cast<const Reorder*>(lv_event_get_user_data(event));
  if (reorder->lifted == nullptr) return;
  lv_area_t list;
  lv_obj_get_coords(reorder->list, &list);
  const int32_t top = list.y1 + get_reorder_slot_top(reorder->layout, reorder->from, reorder->slot);
  const int32_t bottom = top + reorder->layout[reorder->from].height - 1;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = kColorSeparator;
  dsc.bg_opa = LV_OPA_COVER;
  const lv_area_t under{list.x1, bottom - kSeparatorPx + 1, list.x2, bottom};
  lv_draw_rect(lv_event_get_layer(event), &dsc, &under);
  if (reorder->first_index == 0 && reorder->from == 0) {
    const lv_area_t over{list.x1, list.y1, list.x2, list.y1 + kSeparatorPx - 1};
    lv_draw_rect(lv_event_get_layer(event), &dsc, &over);
  }
}

void on_list_deleted(lv_event_t* event) {
  auto* reorder = static_cast<Reorder*>(lv_event_get_user_data(event));
  for (lv_obj_t* row : reorder->rows) lv_anim_delete(row, nullptr);  // a settle's callback never runs on a dead list
  get_guards().erase(reorder->list);  // a later list at the same address gets a guard of its own
  delete reorder;
}

// The drag handle at the row's end: drag_indicator in secondary_label, right-aligned in a Size::touch wide target the
// row's height. A press on it scrolls nothing.
lv_obj_t* make_handle(lv_obj_t* row) {
  lv_obj_t* target = internal::make_box(row);
  lv_obj_set_size(target, size(Size::touch), LV_PCT(100));
  lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(target, LV_OBJ_FLAG_SCROLL_CHAIN);
  tags::tag(target, tags::Kind::widget).is_whole = true;
  lv_obj_t* glyph = icon(target, kIconDragHandle, Role::item, Tone::quiet);
  lv_obj_align(glyph, LV_ALIGN_RIGHT_MID, 0, 0);
  return glyph;
}

// The lifted look: accent_fill (opaque, so the rows sliding under it don't show) and a 2 px accent outline on its
// edges, drawn over everything in it (its separator line too), so nothing in it moves. No shadow, no growing.
void style_lifted(lv_obj_t* row) {
  lv_obj_set_style_bg_color(row, kColorAccentFill, kLiftedState);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, kLiftedState);
  lv_obj_add_event_cb(
      row,
      [](lv_event_t* event) {
        auto* lifted = static_cast<lv_obj_t*>(lv_event_get_current_target(event));
        if (!lv_obj_has_state(lifted, kLiftedState)) return;
        lv_area_t coords;
        lv_obj_get_coords(lifted, &coords);
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.bg_opa = LV_OPA_TRANSP;
        dsc.border_color = kColorAccent;
        dsc.border_width = kLiftedOutlinePx;
        dsc.border_opa = LV_OPA_COVER;
        lv_draw_rect(lv_event_get_layer(event), &dsc, &coords);
      },
      LV_EVENT_DRAW_POST, nullptr);
}

void add_drag_events(lv_obj_t* obj, Reorder* reorder) {
  for (const lv_event_code_t code : kDragCodes) lv_obj_add_event_cb(obj, on_event, code, reorder);
}

}  // namespace

void make_reorderable(std::span<lv_obj_t* const> rows, std::function<void(size_t from, size_t to)> on_move) {
  if (!is_reorderable(rows.size())) {
    // One row: nothing to drag, so no handle; an empty slot in its place keeps the row's value on the others' edge.
    for (lv_obj_t* row : rows) {
      lv_obj_t* slot = internal::make_box(row);
      lv_obj_set_size(slot, size(Size::touch), LV_PCT(100));
      tags::tag(slot, tags::Kind::widget).is_whole = true;
    }
    return;
  }
  lv_obj_t* list = lv_obj_get_parent(rows.front());
  auto* reorder = new Reorder{.on_move = std::move(on_move), .list = list, .guard = get_guard(list)};
  lv_obj_add_event_cb(reorder->list, on_list_deleted, LV_EVENT_DELETE, reorder);
  lv_obj_add_event_cb(reorder->list, draw_gap, LV_EVENT_DRAW_MAIN_END, reorder);
  for (lv_obj_t* row : rows) {
    reorder->rows.push_back(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);  // for the long press; it takes no tap
    style_lifted(row);
    add_drag_events(row, reorder);
    lv_obj_t* glyph = make_handle(row);
    reorder->handles.push_back(glyph);
    add_drag_events(lv_obj_get_parent(glyph), reorder);
  }
}

}  // namespace ui_kit
