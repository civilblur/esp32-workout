// make_reorderable: a grouped list's rows put in another order by a drag, as iOS does it (owner bug report 2026-12-13):
// the handle, the lifted row rising and following the finger, the others sliding to open the gap, the drop settling.
// The sums are ui_kit/reorder_plan.h's; here only the rows' translate_y moves per frame.
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "ui_kit/reorder_plan.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kHandleLinePx = 18;    // each of the handle's three lines
constexpr int32_t kHandleStrokePx = 2;
constexpr int32_t kHandleLineGapPx = 4;  // between the lines
constexpr int32_t kLiftGrowPx = 6;       // each side: a 430 px row about 1.03× as wide
constexpr int32_t kLiftShadowPx = 16;

struct Reorder {
  std::shared_ptr<ReorderTaps> taps;
  std::function<void(size_t, size_t)> on_move;
  lv_obj_t* list = nullptr;
  std::vector<lv_obj_t*> rows;  // in their order when the drag began
  // A drag: the lifted row, where it came from, the slot it would land in, the finger's start, the rows' layout then
  // (before the lifted row went to the front), and each row's flex top after it did (the translate's base).
  lv_obj_t* lifted = nullptr;
  size_t from = 0;
  size_t slot = 0;
  int32_t press_y = 0;
  std::vector<ReorderRow> layout;
  std::vector<int32_t> flex_tops;
  std::vector<int32_t> shown_shifts;
  std::vector<lv_obj_t*> stopped_scrollers;
  bool is_settling = false;
  bool is_settle_cancelled = false;  // the settle's drop was cancelled (kept here: nothing to free if the list goes)
};

void stop_scrolling(Reorder& reorder) {
  for (lv_obj_t* parent = reorder.list; parent != nullptr; parent = lv_obj_get_parent(parent)) {
    if (!lv_obj_has_flag(parent, LV_OBJ_FLAG_SCROLLABLE)) continue;
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    reorder.stopped_scrollers.push_back(parent);
  }
}

void restart_scrolling(Reorder& reorder) {
  for (lv_obj_t* scroller : reorder.stopped_scrollers) lv_obj_add_flag(scroller, LV_OBJ_FLAG_SCROLLABLE);
  reorder.stopped_scrollers.clear();
}

void set_translate_y(void* obj, int32_t value) { lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(obj), value, 0); }

// The lifted look, 0 (flat) to 256 (lifted): wider on both sides, the shadow.
void set_lift(void* obj, int32_t value) {
  auto* row = static_cast<lv_obj_t*>(obj);
  lv_obj_set_style_transform_width(row, kLiftGrowPx * value / 256, 0);
  lv_obj_set_style_shadow_opa(row, static_cast<lv_opa_t>(LV_OPA_50 * value / 256), 0);
}

void animate(lv_obj_t* obj, lv_anim_exec_xcb_t exec, int32_t start, int32_t end, uint32_t duration_ms,
             lv_anim_completed_cb_t on_done = nullptr, void* user_data = nullptr) {
  lv_anim_delete(obj, exec);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, obj);
  lv_anim_set_exec_cb(&anim, exec);
  lv_anim_set_values(&anim, start, end);
  lv_anim_set_duration(&anim, duration_ms);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
  if (on_done != nullptr) {
    lv_anim_set_completed_cb(&anim, on_done);
    lv_anim_set_user_data(&anim, user_data);
  }
  lv_anim_start(&anim);
}

int32_t get_finger_y() {
  lv_indev_t* indev = lv_indev_active();
  if (indev == nullptr) return 0;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  return point.y;
}

bool is_finger_in(lv_obj_t* obj) {
  lv_indev_t* indev = lv_indev_active();
  if (indev == nullptr) return true;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return point.x >= area.x1 && point.x <= area.x2 && point.y >= area.y1 && point.y <= area.y2;
}

// The others slide to open the gap for the slot (only those whose slide changed are animated).
void show_slot(Reorder& reorder) {
  const std::vector<int32_t> shifts = get_reorder_shifts(reorder.layout, reorder.from, reorder.slot);
  for (size_t i = 0; i < reorder.rows.size(); ++i) {
    if (i == reorder.from || shifts[i] == reorder.shown_shifts[i]) continue;
    lv_obj_t* row = reorder.rows[i];
    const int32_t base = reorder.layout[i].top - reorder.flex_tops[i];
    animate(row, set_translate_y, lv_obj_get_style_translate_y(row, 0), base + shifts[i],
            kReorderSlideMs);
  }
  reorder.shown_shifts = shifts;
}

void lift(Reorder& reorder, lv_obj_t* row) {
  if (reorder.lifted != nullptr || reorder.is_settling) return;
  const auto found = std::ranges::find(reorder.rows, row);
  if (found == reorder.rows.end()) return;
  reorder.lifted = row;
  reorder.from = static_cast<size_t>(found - reorder.rows.begin());
  reorder.slot = reorder.from;
  reorder.press_y = get_finger_y();
  reorder.taps->is_lifted_since_press = true;
  stop_scrolling(reorder);
  lv_obj_update_layout(reorder.list);
  // Its height held: a list sized to its content would follow the rows' slides (translate counts in its content).
  lv_obj_set_height(reorder.list, lv_obj_get_height(reorder.list));
  reorder.layout.clear();
  for (lv_obj_t* each : reorder.rows) reorder.layout.push_back({lv_obj_get_y(each), lv_obj_get_height(each)});
  // Above the others: the last child is drawn last. The flex tops it leaves are each row's translate base.
  lv_obj_move_foreground(row);
  lv_obj_update_layout(reorder.list);
  reorder.flex_tops.clear();
  for (lv_obj_t* each : reorder.rows) reorder.flex_tops.push_back(lv_obj_get_y(each));
  reorder.shown_shifts.assign(reorder.rows.size(), 0);
  for (size_t i = 0; i < reorder.rows.size(); ++i) {
    lv_obj_set_style_translate_y(reorder.rows[i], reorder.layout[i].top - reorder.flex_tops[i], 0);
  }
  // The list lets the lifted row stand out past its sides; the row is a raised card of its own.
  lv_obj_set_style_clip_corner(reorder.list, false, 0);
  lv_obj_add_flag(reorder.list, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_set_style_bg_color(row, kColorPressed, 0);  // raised: a step lighter in dark, with the shadow in light
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(row, kRadius, 0);
  lv_obj_set_style_shadow_width(row, kLiftShadowPx, 0);
  lv_obj_set_style_shadow_color(row, lv_color_black(), 0);
  animate(row, set_lift, 0, 256, kReorderLiftMs);
}

void follow(Reorder& reorder) {
  if (reorder.lifted == nullptr || reorder.is_settling) return;
  const int32_t top = get_lifted_top(reorder.layout, reorder.from, reorder.press_y, get_finger_y());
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
  lv_obj_move_to_index(row, static_cast<int32_t>(index));
  if (move) {
    reorder.rows.erase(reorder.rows.begin() + static_cast<std::ptrdiff_t>(move->first));
    reorder.rows.insert(reorder.rows.begin() + static_cast<std::ptrdiff_t>(move->second), row);
  }
  for (lv_obj_t* each : reorder.rows) {
    lv_anim_delete(each, nullptr);
    lv_obj_set_style_translate_y(each, 0, 0);
  }
  set_lift(row, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(row, 0, 0);
  lv_obj_set_style_shadow_width(row, 0, 0);
  lv_obj_set_height(reorder.list, LV_SIZE_CONTENT);
  lv_obj_set_style_clip_corner(reorder.list, true, 0);
  lv_obj_remove_flag(reorder.list, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  restart_scrolling(reorder);
  if (move && reorder.on_move) reorder.on_move(move->first, move->second);
}

void drop(Reorder& reorder, bool is_cancelled) {
  if (reorder.lifted == nullptr || reorder.is_settling) return;
  reorder.is_settling = true;
  if (is_cancelled && reorder.slot != reorder.from) {
    reorder.slot = reorder.from;
    show_slot(reorder);  // the others slide back
  }
  lv_obj_t* row = reorder.lifted;
  const int32_t target = get_reorder_slot_top(reorder.layout, reorder.from, reorder.slot) - reorder.flex_tops[reorder.from];
  animate(row, set_lift, 256, 0, kReorderLiftMs);
  reorder.is_settle_cancelled = is_cancelled;
  // A list deleted mid-settle deletes this animation first (on_list_deleted): the callback never runs on a freed one.
  animate(row, set_translate_y, lv_obj_get_style_translate_y(row, 0), target, kReorderLiftMs,
          [](lv_anim_t* anim) {
            auto* settled = static_cast<Reorder*>(lv_anim_get_user_data(anim));
            finish(*settled, settled->is_settle_cancelled);
          },
          &reorder);
}

lv_obj_t* get_row(Reorder& reorder, lv_obj_t* target) {
  for (lv_obj_t* at = target; at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_get_parent(at) == reorder.list) return at;
  }
  return nullptr;
}

void on_event(lv_event_t* event) {
  // Only the drag's events touch the list's state. The list's LV_EVENT_DELETE frees it before its rows and handles get
  // theirs (lv_obj_tree.c), so any other event, LV_EVENT_DELETE above all, returns first (final review I3).
  const lv_event_code_t code = lv_event_get_code(event);
  if (code != LV_EVENT_PRESSED && code != LV_EVENT_LONG_PRESSED && code != LV_EVENT_PRESSING &&
      code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
    return;
  }
  auto* reorder = static_cast<Reorder*>(lv_event_get_user_data(event));
  auto* target = static_cast<lv_obj_t*>(lv_event_get_current_target(event));
  lv_obj_t* row = get_row(*reorder, target);
  if (row == nullptr) return;
  const bool is_handle = target != row;
  switch (code) {
    case LV_EVENT_PRESSED:
      if (!is_handle) reorder->taps->is_lifted_since_press = false;
      if (is_handle) lift(*reorder, row);  // the handle lifts at once
      break;
    case LV_EVENT_LONG_PRESSED:
      if (!is_handle) lift(*reorder, row);
      break;
    case LV_EVENT_PRESSING:
      if (reorder->lifted == row) follow(*reorder);
      break;
    case LV_EVENT_RELEASED:
      if (reorder->lifted == row) drop(*reorder, !is_finger_in(reorder->list));
      break;
    case LV_EVENT_PRESS_LOST:
      if (reorder->lifted == row) drop(*reorder, true);
      break;
    default: break;
  }
}

// The drag handle (≡): three short lines in the chevron colour, at the right of a Size::touch wide touch area, at the
// row's right edge (inside its Inset::card).
lv_obj_t* make_handle(lv_obj_t* row) {
  lv_obj_t* handle = internal::make_box(row);
  lv_obj_set_size(handle, size(Size::touch), LV_PCT(100));
  lv_obj_add_flag(handle, LV_OBJ_FLAG_CLICKABLE);
  // Out of the row's flow, in room the row keeps for it at its right: the row's items (a chevron, a value) end where
  // they did plus the handle's width, and the gaps between them stay the row's own.
  lv_obj_add_flag(handle, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_style_pad_right(row, inset(Inset::card) + size(Size::touch), 0);
  lv_obj_align(handle, LV_ALIGN_RIGHT_MID, size(Size::touch), 0);
  tags::tag(handle, tags::Kind::widget);
  internal::on_event(handle, LV_EVENT_DRAW_MAIN, [](lv_event_t* e) {
    lv_obj_t* box = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    lv_area_t coords;
    lv_obj_get_coords(box, &coords);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = kColorChevron;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = kHandleStrokePx / 2;
    const int32_t height = 3 * kHandleStrokePx + 2 * kHandleLineGapPx;
    const int32_t top = (coords.y1 + coords.y2 + 1 - height) / 2;
    for (int32_t line = 0; line < 3; ++line) {
      const int32_t y = top + line * (kHandleStrokePx + kHandleLineGapPx);
      const lv_area_t area{coords.x2 - kHandleLinePx + 1, y, coords.x2, y + kHandleStrokePx - 1};
      lv_draw_rect(lv_event_get_layer(e), &dsc, &area);
    }
  });
  return handle;
}

void on_list_deleted(lv_event_t* event) {
  auto* reorder = static_cast<Reorder*>(lv_event_get_user_data(event));
  for (lv_obj_t* row : reorder->rows) lv_anim_delete(row, nullptr);  // a settle's callback never runs on a dead list
  delete reorder;
}

}  // namespace

void make_reorderable(lv_obj_t* list, std::shared_ptr<ReorderTaps> taps,
                      std::function<void(size_t from, size_t to)> on_move) {
  if (lv_obj_get_child_count(list) < 2) return;
  auto* reorder = new Reorder{.taps = std::move(taps), .on_move = std::move(on_move), .list = list};
  lv_obj_add_event_cb(list, on_list_deleted, LV_EVENT_DELETE, reorder);
  for (uint32_t child = 0; child < lv_obj_get_child_count(list); ++child) {
    lv_obj_t* row = lv_obj_get_child(list, static_cast<int32_t>(child));
    reorder->rows.push_back(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, on_event, LV_EVENT_ALL, reorder);
    lv_obj_add_event_cb(make_handle(row), on_event, LV_EVENT_ALL, reorder);
  }
}

}  // namespace ui_kit
