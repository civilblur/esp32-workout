#include "sim_tab_check.h"

#include <algorithm>
#include <string>

#include "lvgl.h"
#include "sim_display.h"
#include "ui_kit/tokens.h"

namespace sim {
namespace {

// Room kept free above the tab bar: content flush on it reads as cut off.
constexpr int32_t kTabBarClearancePx = 4;

// A list that scrolls (ui_kit::make_scroll_column), or a row that scrolls sideways (MUSIC's TRIGGERS,
// ui_kit::make_trigger_row): it clips what it holds.
bool is_scroll_list(lv_obj_t* obj) {
  return lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) &&
         (lv_obj_get_scroll_dir(obj) == LV_DIR_VER || lv_obj_get_scroll_dir(obj) == LV_DIR_HOR);
}

// Fails when a descendant of obj reaches into the kTabBarClearancePx above limit_y (the tab bar's top) or past the
// screen's sides. Returns false once failed.
bool check_inside(lv_obj_t* obj, int32_t limit_y, const char* what) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
    lv_area_t area;
    lv_obj_get_coords(child, &area);
    if (area.y2 >= limit_y - kTabBarClearancePx || area.x1 < 0 || area.x2 >= kScreenPx) {
      set_sim_scenario_failed(std::string(what) + ": an object at y " + std::to_string(area.y1) + ".." +
                              std::to_string(area.y2) + ", x " + std::to_string(area.x1) + ".." +
                              std::to_string(area.x2) + " reaches past the tab bar (top " + std::to_string(limit_y) + ", " +
                              std::to_string(kTabBarClearancePx) + " px kept free above it) or the screen's side");
      return false;
    }
    if (!is_scroll_list(child) && !check_inside(child, limit_y, what)) return false;
  }
  return true;
}

// Fails when two neighbours in a flex row (a row's text and its countdown) overlap. Returns false once failed.
bool check_row_siblings(lv_obj_t* obj, const char* what) {
  const uint32_t count = lv_obj_get_child_count(obj);
  // LV_FLEX_FLOW_ROW is 0, the default: only an object with the flex layout is a row (art shapes overlap freely).
  const bool is_row = lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_FLEX &&
                      lv_obj_get_style_flex_flow(obj, LV_PART_MAIN) == LV_FLEX_FLOW_ROW;
  for (uint32_t index = 0; index < count; ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
    // A floating child (a picker's selection band) sits behind the row on purpose.
    const auto is_floating = [](lv_obj_t* o) { return lv_obj_has_flag(o, LV_OBJ_FLAG_FLOATING); };
    if (is_row && index + 1 < count && !is_floating(child) &&
        !is_floating(lv_obj_get_child(obj, static_cast<int32_t>(index + 1)))) {
      lv_obj_t* next = lv_obj_get_child(obj, static_cast<int32_t>(index + 1));
      lv_area_t a, b;
      lv_obj_get_coords(child, &a);
      lv_obj_get_coords(next, &b);
      const bool is_overlapping_vertically = a.y1 <= b.y2 && b.y1 <= a.y2;
      if (!lv_obj_has_flag(next, LV_OBJ_FLAG_HIDDEN) && is_overlapping_vertically && a.x2 >= b.x1 && a.x1 < b.x2 &&
          lv_area_get_width(&a) > 0 && lv_area_get_width(&b) > 0) {
        set_sim_scenario_failed(std::string(what) + ": two neighbours in a row overlap at x " + std::to_string(b.x1) +
                                ".." + std::to_string(a.x2));
        return false;
      }
    }
    if (!check_row_siblings(child, what)) return false;
  }
  return true;
}

// LVGL 9.2 keeps its area helpers private: these two are enough here.
bool is_inside(const lv_area_t& inner, const lv_area_t& outer) {
  return inner.x1 >= outer.x1 && inner.y1 >= outer.y1 && inner.x2 <= outer.x2 && inner.y2 <= outer.y2;
}

bool intersect(lv_area_t* out, const lv_area_t& a, const lv_area_t& b) {
  out->x1 = std::max(a.x1, b.x1);
  out->y1 = std::max(a.y1, b.y1);
  out->x2 = std::min(a.x2, b.x2);
  out->y2 = std::min(a.y2, b.y2);
  return out->x1 <= out->x2 && out->y1 <= out->y2;
}

bool is_scroller(lv_obj_t* obj) {
  return lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) || lv_obj_check_type(obj, &lv_roller_class) ||
         lv_obj_check_type(obj, &lv_textarea_class);
}

std::string to_text(const lv_area_t& area) {
  return "y " + std::to_string(area.y1) + ".." + std::to_string(area.y2) + ", x " + std::to_string(area.x1) + ".." +
         std::to_string(area.x2);
}

lv_obj_t* find_keyboard(lv_obj_t* obj) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    if (lv_obj_check_type(child, &lv_buttonmatrix_class)) return child;
    if (lv_obj_t* found = find_keyboard(child)) return found;
  }
  return nullptr;
}

// clip: the part of obj's children that can be seen (the screen, cut down by every scroll area above them).
bool check_page_object(lv_obj_t* obj, const lv_area_t& clip, lv_obj_t* keyboard, const char* what) {
  lv_area_t parent_area;
  lv_obj_get_coords(obj, &parent_area);
  // A scroll area may hold more than it shows; an icon-sized box (a notice's symbol, the clear button's dot) holds a
  // glyph whose line box is taller than the drawn glyph.
  // Only a small box whose children are all labels counts: a small box holding anything else must contain it.
  bool holds_only_labels = true;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!lv_obj_check_type(lv_obj_get_child(obj, static_cast<int32_t>(index)), &lv_label_class)) {
      holds_only_labels = false;
    }
  }
  const bool is_icon = holds_only_labels && lv_area_get_width(&parent_area) < ui_kit::kMinTouchPx &&
                       lv_area_get_height(&parent_area) < ui_kit::kMinTouchPx;
  const bool may_overflow = is_scroller(obj) || is_icon;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || child == keyboard) continue;
    lv_area_t area;
    lv_obj_get_coords(child, &area);
    if (lv_area_get_width(&area) <= 0 || lv_area_get_height(&area) <= 0) continue;
    if (!may_overflow && !is_inside(area, parent_area)) {
      set_sim_scenario_failed(std::string(what) + ": an object at " + to_text(area) + " sticks out of its box at " +
                              to_text(parent_area) + " (clipped)");
      return false;
    }
    lv_area_t visible;
    if (!intersect(&visible, area, clip)) continue;  // scrolled out of sight
    if (keyboard != nullptr) {
      lv_area_t keys;
      lv_obj_get_coords(keyboard, &keys);
      lv_area_t overlap;
      if (intersect(&overlap, visible, keys)) {
        set_sim_scenario_failed(std::string(what) + ": an object at " + to_text(visible) + " shows over the keyboard");
        return false;
      }
    }
    if (!check_page_object(child, visible, keyboard, what)) return false;
  }
  return true;
}

}  // namespace

void check_page_layout(const char* what) {
  lv_obj_t* screen = lv_screen_active();
  lv_obj_update_layout(screen);
  const lv_area_t whole{0, 0, kScreenPx - 1, kScreenPx - 1};
  lv_area_t screen_area;
  lv_obj_get_coords(screen, &screen_area);
  if (!is_inside(screen_area, whole)) {
    set_sim_scenario_failed(std::string(what) + ": the screen is not 480 x 480");
    return;
  }
  lv_obj_t* keyboard = find_keyboard(screen);
  if (keyboard != nullptr && lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN)) keyboard = nullptr;  // not on screen
  // A keyboard docked in a layer (a full-screen floating box, ui_kit::open_search_layer): the page under the layer's
  // scrim may run under the keys; nothing in the layer may.
  lv_obj_t* layer = keyboard;
  while (layer != nullptr && lv_obj_get_parent(layer) != screen) layer = lv_obj_get_parent(layer);
  const bool is_in_layer = layer != nullptr && layer != keyboard && lv_obj_has_flag(layer, LV_OBJ_FLAG_FLOATING) &&
                           lv_obj_get_width(layer) >= kScreenPx && lv_obj_get_height(layer) >= kScreenPx;
  if (is_in_layer) {
    if (!check_page_object(screen, whole, nullptr, what)) return;
    if (!check_page_object(layer, whole, keyboard, what)) return;
  } else if (!check_page_object(screen, whole, keyboard, what)) {
    return;
  }
  check_row_siblings(screen, what);
}

namespace {

// A bottom fade on show: a floating child of the list, not hidden, whose bottom is the list's bottom edge.
bool has_visible_fade(lv_obj_t* list, const lv_area_t& list_area) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_t* child = lv_obj_get_child(list, static_cast<int32_t>(index));
    if (!lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING) || lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
    lv_area_t area;
    lv_obj_get_coords(child, &area);
    if (area.y2 >= list_area.y2 - 1) return true;
  }
  return false;
}

}  // namespace

void check_tab_layout(const char* what) {
  lv_obj_t* screen = lv_screen_active();
  lv_obj_update_layout(screen);
  lv_obj_t* content = lv_obj_get_child(screen, 1);
  lv_area_t tab_bar;
  lv_obj_get_coords(app_shell::get_frame_tab_bar(content), &tab_bar);
  if (lv_obj_has_flag(content, LV_OBJ_FLAG_SCROLLABLE)) {
    // A scrolling list (a day with the event band, the Tidtabell tab; owner 2026-12-08): it clips what it holds, so
    // the list itself ends above the tab bar, and what it holds is checked as a page's (inside its boxes, nothing past
    // the screen's sides, seen only through the list). A tab that may not scroll is never made scrollable.
    lv_area_t list;
    lv_obj_get_coords(content, &list);
    if (list.y2 >= tab_bar.y1 || list.x1 < 0 || list.x2 >= kScreenPx) {
      set_sim_scenario_failed(std::string(what) + ": the scrolling list at " + to_text(list) + " reaches the tab bar");
      return;
    }
    for (uint32_t index = 0; index < lv_obj_get_child_count(content); ++index) {
      lv_area_t area;
      lv_obj_get_coords(lv_obj_get_child(content, static_cast<int32_t>(index)), &area);
      if (area.x1 < list.x1 || area.x2 > list.x2) {
        set_sim_scenario_failed(std::string(what) + ": an item at " + to_text(area) + " is wider than the list");
        return;
      }
    }
    // More below the list's edge (a card cut at the tab bar): the bottom fade must show (ui_kit::fade_bottom), so a
    // cut line reads as "more below", never as a broken card (Task 34 UX review H1).
    if (lv_obj_get_scroll_bottom(content) > 0 && !has_visible_fade(content, list)) {
      set_sim_scenario_failed(std::string(what) + ": the list holds more below the tab bar but shows no bottom fade");
      return;
    }
    if (!check_page_object(content, list, nullptr, what)) return;
    check_row_siblings(content, what);
    return;
  }
  if (!check_inside(content, tab_bar.y1, what)) return;
  check_row_siblings(content, what);
}

}  // namespace sim
