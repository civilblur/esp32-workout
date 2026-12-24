#include "sim_layout_check.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "lvgl.h"
#include "sim_display.h"
#include "src/misc/lv_text_private.h"
#include "src/widgets/span/lv_span_private.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/roles.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::tags::Kind;
using ui_kit::tags::Tag;

constexpr int32_t kTolerancePx = 1;

std::string to_text(const lv_area_t& area) {
  return "x " + std::to_string(area.x1) + ".." + std::to_string(area.x2) + ", y " + std::to_string(area.y1) + ".." +
         std::to_string(area.y2);
}

const char* get_role_name(Role role) {
  switch (role) {
    case Role::title: return "title";
    case Role::heading: return "heading";
    case Role::date_line: return "date_line";
    case Role::body: return "body";
    case Role::quiet: return "quiet";
    case Role::caption: return "caption";
    case Role::trip_strip: return "trip_strip";
    case Role::countdown_word: return "countdown_word";
    case Role::big_value: return "big_value";
    case Role::compact_value: return "compact_value";
    case Role::big_countdown_value: return "big_countdown_value";
    case Role::row_value: return "row_value";
    case Role::row_word: return "row_word";
    case Role::ring_word: return "ring_word";
    case Role::ring_text: return "ring_text";
    case Role::ring_state: return "ring_state";
    case Role::button: return "button";
    case Role::reading: return "reading";
  }
  return "?";
}

const char* get_gap_name(Gap gap) {
  switch (gap) {
    case Gap::paragraph: return "paragraph";
    case Gap::tight: return "tight";
    case Gap::in_line: return "in_line";
    case Gap::icon_text: return "icon_text";
    case Gap::in_group: return "in_group";
    case Gap::columns: return "columns";
    case Gap::between_cards: return "between_cards";
    case Gap::between_groups: return "between_groups";
    case Gap::between_sections: return "between_sections";
    case Gap::under_bar: return "under_bar";
  }
  return "?";
}

bool fail(std::string_view scenario, const std::string& reason) {
  set_sim_scenario_failed(std::string(scenario) + " layout system: " + reason);
  return false;
}

bool is_text(lv_obj_t* obj) {
  return lv_obj_check_type(obj, &lv_label_class) || lv_obj_check_type(obj, &lv_spangroup_class);
}

std::string describe(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_label_class)) return "\"" + std::string(lv_label_get_text(obj)) + "\"";
  if (lv_obj_check_type(obj, &lv_spangroup_class)) {
    std::string text;
    for (uint32_t index = 0; index < lv_spangroup_get_span_count(obj); ++index) {
      const lv_span_t* span = lv_spangroup_get_child(obj, static_cast<int32_t>(index));
      if (span->txt != nullptr) text += span->txt;
    }
    return "\"" + text + "\"";
  }
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return "an object at " + to_text(area);
}

bool is_shown(lv_obj_t* obj) {
  return !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) && lv_obj_get_style_opa(obj, LV_PART_MAIN) > LV_OPA_TRANSP &&
         lv_obj_get_width(obj) > 0 && lv_obj_get_height(obj) > 0;
}

// Widgets that draw their own inside (a wheel, the keyboard, a text area) and artwork are not laid out in roles.
bool is_opaque_widget(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_roller_class) || lv_obj_check_type(obj, &lv_buttonmatrix_class) ||
      lv_obj_check_type(obj, &lv_textarea_class) || lv_obj_check_type(obj, &lv_switch_class) ||
      lv_obj_check_type(obj, &lv_slider_class) || lv_obj_check_type(obj, &lv_arc_class) ||
      lv_obj_check_type(obj, &lv_spinner_class) || lv_obj_check_type(obj, &lv_bar_class) ||
      lv_obj_check_type(obj, &lv_line_class)) {
    return true;
  }
  const Tag* tag = ui_kit::tags::get_tag(obj);
  return tag != nullptr && tag->kind == Kind::icon;
}

// ---- 1. Line boxes ----

int32_t get_line_count(lv_obj_t* obj, Role role) {
  const int32_t height = lv_obj_get_height(obj);
  return std::max<int32_t>(1, (height + ui_kit::line_box(role) / 2) / ui_kit::line_box(role));
}

bool check_line_boxes(std::string_view scenario, lv_obj_t* obj) {
  if (!is_shown(obj)) return true;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->kind == Kind::icon) {
    if (lv_obj_check_type(obj, &lv_label_class) && lv_obj_get_height(obj) != tag->icon_px) {
      return fail(scenario, "the icon " + describe(obj) + " is " + std::to_string(lv_obj_get_height(obj)) +
                                " px tall, its box is " + std::to_string(tag->icon_px));
    }
    return true;
  }
  if (is_text(obj)) {
    if (tag == nullptr || tag->kind != Kind::text) {
      return fail(scenario, describe(obj) + " is a text without a type role (make it with ui_kit::text)");
    }
    const int32_t box = ui_kit::line_box(tag->role);
    const int32_t height = lv_obj_get_height(obj);
    if (height % box != 0) {
      return fail(scenario, describe(obj) + " (" + get_role_name(tag->role) + ") is " + std::to_string(height) +
                                " px tall, not a whole number of its " + std::to_string(box) + " px line box");
    }
    return true;
  }
  if (is_opaque_widget(obj)) return true;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!check_line_boxes(scenario, lv_obj_get_child(obj, static_cast<int32_t>(index)))) return false;
  }
  return true;
}

// ---- 2. Spacing ----

bool has_pad(lv_obj_t* obj) {
  return lv_obj_get_style_pad_row(obj, LV_PART_MAIN) != 0 || lv_obj_get_style_pad_column(obj, LV_PART_MAIN) != 0 ||
         lv_obj_get_style_pad_top(obj, LV_PART_MAIN) != 0 || lv_obj_get_style_pad_bottom(obj, LV_PART_MAIN) != 0 ||
         lv_obj_get_style_pad_left(obj, LV_PART_MAIN) != 0 || lv_obj_get_style_pad_right(obj, LV_PART_MAIN) != 0;
}

bool check_tagged_containers(std::string_view scenario, lv_obj_t* obj) {
  if (!is_shown(obj) || is_text(obj) || is_opaque_widget(obj)) return true;
  const bool is_flex = lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_FLEX;
  if (is_flex && has_pad(obj) && ui_kit::tags::get_tag(obj) == nullptr) {
    return fail(scenario, "a flex container at " + [&] {
      lv_area_t area;
      lv_obj_get_coords(obj, &area);
      return to_text(area);
    }() + " has padding or a gap but no spacing role (make it with ui_kit::stack, line or card)");
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!check_tagged_containers(scenario, lv_obj_get_child(obj, static_cast<int32_t>(index)))) return false;
  }
  return true;
}

// What shows of an object: its box, and what each of its edges is made of (a role's text or "box").
struct Visible {
  lv_area_t area{};
  std::string top_kind, bottom_kind, left_kind, right_kind;
};

int32_t get_cap_height(const lv_font_t* font) {
  lv_font_glyph_dsc_t glyph{};
  if (!lv_font_get_glyph_dsc(font, &glyph, 'H', 0)) return lv_font_get_line_height(font) - font->base_line;
  return glyph.box_h + glyph.ofs_y;
}

// A text's visible band: from its first line's capitals to its last line's descent (font metrics, so independent of
// the string).
lv_area_t get_text_band(lv_obj_t* obj, Role role) {
  lv_area_t content;
  lv_obj_get_content_coords(obj, &content);
  const lv_font_t* font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
  int32_t line_height = lv_font_get_line_height(font);
  if (lv_obj_check_type(obj, &lv_spangroup_class)) line_height = lv_spangroup_get_max_line_height(obj);
  const int32_t first_baseline = content.y1 + line_height - font->base_line;
  const int32_t last_baseline = first_baseline + (get_line_count(obj, role) - 1) * ui_kit::line_box(role);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return {area.x1, first_baseline - get_cap_height(font), area.x2, last_baseline + font->base_line};
}

bool is_drawn_box(lv_obj_t* obj) {
  return lv_obj_get_style_bg_opa(obj, LV_PART_MAIN) > LV_OPA_TRANSP || lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE) ||
         lv_obj_get_style_border_width(obj, LV_PART_MAIN) > 0 || is_opaque_widget(obj);
}

std::optional<Visible> get_visible(lv_obj_t* obj) {
  if (!is_shown(obj) || lv_obj_has_flag(obj, LV_OBJ_FLAG_FLOATING)) return std::nullopt;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->is_whole) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    return Visible{area, "box", "box", "box", "box"};
  }
  if (is_text(obj) && tag != nullptr && tag->kind == Kind::text) {
    const std::string kind = get_role_name(tag->role);
    return Visible{get_text_band(obj, tag->role), kind, kind, kind, kind};
  }
  if (is_drawn_box(obj) || lv_obj_get_child_count(obj) == 0) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    if (lv_obj_get_child_count(obj) == 0 && !is_drawn_box(obj) && !is_text(obj)) return std::nullopt;  // empty room
    return Visible{area, "box", "box", "box", "box"};
  }
  std::optional<Visible> all;
  std::optional<lv_area_t> dot;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child_obj = lv_obj_get_child(obj, static_cast<int32_t>(index));
    const Tag* child_tag = ui_kit::tags::get_tag(child_obj);
    // A line badge shows as its number top to bottom (the dot sits inside the number's line box), but starts at its
    // dot: across, what comes before a badge is measured to the dot ("badge"), not to the number after it.
    if (child_tag != nullptr && child_tag->layout_key == "badge_dot" && lv_obj_get_child_count(obj) > 1) {
      if (is_shown(child_obj)) {
        lv_area_t area;
        lv_obj_get_coords(child_obj, &area);
        dot = area;
      }
      continue;
    }
    const std::optional<Visible> child = get_visible(child_obj);
    if (!child) continue;
    if (!all) {
      all = child;
      continue;
    }
    if (child->area.y1 < all->area.y1) all->top_kind = child->top_kind;
    if (child->area.y2 > all->area.y2) all->bottom_kind = child->bottom_kind;
    if (child->area.x1 < all->area.x1) all->left_kind = child->left_kind;
    if (child->area.x2 > all->area.x2) all->right_kind = child->right_kind;
    all->area.x1 = std::min(all->area.x1, child->area.x1);
    all->area.y1 = std::min(all->area.y1, child->area.y1);
    all->area.x2 = std::max(all->area.x2, child->area.x2);
    all->area.y2 = std::max(all->area.y2, child->area.y2);
  }
  if (all && dot) {
    if (dot->x1 < all->area.x1) all->left_kind = "badge";
    if (dot->x2 > all->area.x2) all->right_kind = "badge";
    all->area.x1 = std::min(all->area.x1, dot->x1);
    all->area.x2 = std::max(all->area.x2, dot->x2);
  }
  return all;
}

struct GapSample {
  int32_t px;
  std::string where;
};

void collect_gaps(lv_obj_t* obj, std::map<std::string, std::vector<GapSample>>* gaps) {
  if (!is_shown(obj) || is_text(obj) || is_opaque_widget(obj)) return;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  const bool is_spaced = tag != nullptr && (tag->kind == Kind::container || tag->kind == Kind::card) && tag->gap &&
                         lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_FLEX;
  const lv_flex_align_t main_place = lv_obj_get_style_flex_main_place(obj, LV_PART_MAIN);
  const bool is_spread = main_place == LV_FLEX_ALIGN_SPACE_BETWEEN || main_place == LV_FLEX_ALIGN_SPACE_AROUND ||
                         main_place == LV_FLEX_ALIGN_SPACE_EVENLY;
  if (is_spaced && !is_spread) {
    const bool is_column = tag->is_column;
    std::optional<Visible> previous;
    for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
      lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
      const std::optional<Visible> visible = get_visible(child);
      if (!visible) continue;
      if (previous) {
        const Tag* child_tag = ui_kit::tags::get_tag(child);
        const Gap role = child_tag != nullptr && child_tag->gap_before ? *child_tag->gap_before : *tag->gap;
        const bool is_same_row = previous->area.y2 >= visible->area.y1 && visible->area.y2 >= previous->area.y1;
        if (is_column || is_same_row) {
          const int32_t px = is_column ? visible->area.y1 - previous->area.y2 - 1
                                       : visible->area.x1 - previous->area.x2 - 1;
          const std::string key = std::string(get_gap_name(role)) + (is_column ? " down " : " across ") +
                                  (is_column ? previous->bottom_kind : previous->right_kind) + " → " +
                                  (is_column ? visible->top_kind : visible->left_kind);
          (*gaps)[key].push_back({px, to_text(previous->area) + " to " + to_text(visible->area)});
        }
      }
      previous = visible;
    }
  }
  // A card's text starts at one distance from its top and left edge in every card.
  if (tag != nullptr && tag->kind == Kind::card) {
    lv_area_t card_area;
    lv_obj_get_coords(obj, &card_area);
    std::optional<Visible> inside;
    for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
      const std::optional<Visible> child = get_visible(lv_obj_get_child(obj, static_cast<int32_t>(index)));
      if (!child) continue;
      if (!inside) {
        inside = child;
      } else {
        if (child->area.y1 < inside->area.y1) inside->top_kind = child->top_kind;
        if (child->area.x1 < inside->area.x1) inside->left_kind = child->left_kind;
        inside->area.y1 = std::min(inside->area.y1, child->area.y1);
        inside->area.x1 = std::min(inside->area.x1, child->area.x1);
      }
    }
    if (inside) {
      const std::string top = "card inset top → ";
      (*gaps)[top + inside->top_kind].push_back({inside->area.y1 - card_area.y1, to_text(card_area)});
      (*gaps)["card inset left → " + inside->left_kind].push_back({inside->area.x1 - card_area.x1, to_text(card_area)});
    }
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_gaps(lv_obj_get_child(obj, static_cast<int32_t>(index)), gaps);
  }
}

bool check_gaps(std::string_view scenario, lv_obj_t* root) {
  std::map<std::string, std::vector<GapSample>> gaps;
  collect_gaps(root, &gaps);
  const bool is_debug = std::getenv("SIM_GAP_DEBUG") != nullptr;
  for (const auto& [key, samples] : gaps) {
    const auto [low, high] = std::minmax_element(samples.begin(), samples.end(),
                                                 [](const GapSample& a, const GapSample& b) { return a.px < b.px; });
    if (is_debug) {
      std::fprintf(stderr, "gap %s: %d..%d (%zu)\n", key.c_str(), static_cast<int>(low->px),
                   static_cast<int>(high->px), samples.size());
    }
    if (high->px - low->px > kTolerancePx) {
      return fail(scenario, "gaps of one spacing role differ, " + key + ": " + std::to_string(low->px) + " px (" +
                                low->where + ") and " + std::to_string(high->px) + " px (" + high->where + ")");
    }
  }
  return true;
}

// ---- 3. H1 ----

void collect_text_tags(lv_obj_t* obj, std::vector<std::pair<lv_obj_t*, Role>>* texts) {
  if (!is_shown(obj)) return;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (is_text(obj)) {
    if (tag != nullptr && tag->kind == Kind::text) texts->emplace_back(obj, tag->role);
    return;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_text_tags(lv_obj_get_child(obj, static_cast<int32_t>(index)), texts);
  }
}

bool is_value_role(Role role) {
  return role == Role::big_value || role == Role::compact_value || role == Role::big_countdown_value ||
         role == Role::row_value || role == Role::row_word || role == Role::ring_word || role == Role::ring_text || role == Role::ring_state;
}

// A value: a value role, or a value text ("Gå nu", "1h") in a value box in the number's place (GLOSSARY "Value text").
bool is_value(lv_obj_t* obj, Role role) {
  if (is_value_role(role)) return true;
  const Tag* parent = ui_kit::tags::get_tag(lv_obj_get_parent(obj));
  return parent != nullptr && parent->kind == Kind::value_box;
}

bool check_h1(std::string_view scenario, lv_obj_t* root) {
  std::vector<std::pair<lv_obj_t*, Role>> texts;
  collect_text_tags(root, &texts);
  int32_t value_box = 0;
  for (const auto& [obj, role] : texts) {
    if (is_value_role(role)) value_box = std::max(value_box, ui_kit::line_box(role));
  }
  if (value_box == 0) return true;
  for (const auto& [obj, role] : texts) {
    if (is_value(obj, role)) continue;
    if (ui_kit::line_box(role) >= value_box) {
      return fail(scenario, "H1: " + describe(obj) + " (" + get_role_name(role) + ", " +
                                std::to_string(ui_kit::line_box(role)) + " px) is as tall as the value (" +
                                std::to_string(value_box) + " px)");
    }
  }
  return true;
}

// ---- 4. The space bar ----

lv_obj_t* find_keyboard(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_buttonmatrix_class) && !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_keyboard(lv_obj_get_child(obj, static_cast<int32_t>(index)))) return found;
  }
  return nullptr;
}

struct SpaceKey {
  bool is_found = false;
  lv_area_t area{};
};

void record_space_key(lv_event_t* e) {
  lv_obj_t* keyboard = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_draw_task_t* task = lv_event_get_draw_task(e);
  const auto* base = static_cast<lv_draw_dsc_base_t*>(lv_draw_task_get_draw_dsc(task));
  if (base->part != LV_PART_ITEMS || lv_draw_task_get_type(task) != LV_DRAW_TASK_TYPE_FILL) return;
  const char* text = lv_buttonmatrix_get_button_text(keyboard, static_cast<uint32_t>(base->id1));
  if (text == nullptr || std::string_view(text) != " ") return;
  auto* key = static_cast<SpaceKey*>(lv_event_get_user_data(e));
  key->is_found = true;
  lv_draw_task_get_area(task, &key->area);
}

bool check_space_bar(std::string_view scenario, lv_obj_t* root) {
  lv_obj_t* keyboard = find_keyboard(root);
  if (keyboard == nullptr) return true;
  SpaceKey key;
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
  lv_obj_add_event_cb(keyboard, record_space_key, LV_EVENT_DRAW_TASK_ADDED, &key);
  lv_obj_invalidate(keyboard);
  lv_refr_now(nullptr);
  lv_obj_remove_event_cb_with_user_data(keyboard, record_space_key, &key);
  if (!key.is_found) return fail(scenario, "the keyboard has no space bar");
  lv_area_t area;
  lv_obj_get_coords(keyboard, &area);
  const int32_t keyboard_middle2 = area.x1 + area.x2;
  const int32_t key_middle2 = key.area.x1 + key.area.x2;
  if (std::abs(keyboard_middle2 - key_middle2) > 2 * kTolerancePx) {
    return fail(scenario, "the space bar at x " + std::to_string(key.area.x1) + ".." + std::to_string(key.area.x2) +
                              " is not in the middle of the keyboard at x " + std::to_string(area.x1) + ".." +
                              std::to_string(area.x2));
  }
  return true;
}

// ---- 5. Sizes per layout ----

lv_obj_t* find_tagged(lv_obj_t* obj, bool (*is_match)(const Tag&)) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    const Tag* tag = ui_kit::tags::get_tag(child);
    if (tag != nullptr && is_match(*tag)) return child;
    if (lv_obj_t* found = find_tagged(child, is_match)) return found;
  }
  return nullptr;
}

bool is_internal_key(const std::string& key) {
  return key == "row_icon" || key == "section_header" || key == "badge_dot";
}

void collect_keyed(lv_obj_t* obj, std::vector<lv_obj_t*>* keyed) {
  if (!is_shown(obj)) return;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && !tag->layout_key.empty() && !is_internal_key(tag->layout_key)) keyed->push_back(obj);
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_keyed(lv_obj_get_child(obj, static_cast<int32_t>(index)), keyed);
  }
}

void record_layouts(std::string_view scenario, lv_obj_t* root) {
  const char* path = std::getenv("SIM_LAYOUT_JSON");
  if (path == nullptr) return;
  std::vector<lv_obj_t*> keyed;
  collect_keyed(root, &keyed);
  std::FILE* file = std::fopen(path, "a");
  if (file == nullptr) return;
  std::map<std::string, int32_t> counts;
  for (lv_obj_t* obj : keyed) {
    const Tag& tag = *ui_kit::tags::get_tag(obj);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    std::string tops;
    if (lv_obj_t* lines = find_tagged(obj, [](const Tag& t) { return t.is_lines; })) {
      for (uint32_t index = 0; index < lv_obj_get_child_count(lines); ++index) {
        lv_obj_t* line = lv_obj_get_child(lines, static_cast<int32_t>(index));
        if (!is_shown(line) && lv_obj_get_height(line) == 0) continue;
        lv_area_t line_area;
        lv_obj_get_coords(line, &line_area);
        tops += (tops.empty() ? "" : ", ") + std::to_string(line_area.y1 - area.y1);
      }
    }
    int32_t value_top = -1;
    if (lv_obj_t* value = find_tagged(obj, [](const Tag& t) { return t.kind == Kind::value_box; })) {
      lv_area_t value_area;
      lv_obj_get_coords(value, &value_area);
      value_top = value_area.y1 - area.y1;
    }
    // The top of the next item laid out under it in its parent (-1: none), so check_layout.py measures the real gap
    // under the event band rather than assuming one.
    int32_t next_top = -1;
    if (lv_obj_t* parent = lv_obj_get_parent(obj)) {
      bool is_after = false;
      for (uint32_t index = 0; index < lv_obj_get_child_count(parent); ++index) {
        lv_obj_t* sibling = lv_obj_get_child(parent, static_cast<int32_t>(index));
        if (sibling == obj) {
          is_after = true;
          continue;
        }
        if (!is_after || !is_shown(sibling) || lv_obj_has_flag(sibling, LV_OBJ_FLAG_FLOATING)) continue;
        lv_area_t sibling_area;
        lv_obj_get_coords(sibling, &sibling_area);
        next_top = sibling_area.y1;
        break;
      }
    }
    std::fprintf(file,
                 "{\"scenario\": \"%.*s\", \"layout\": \"%s\", \"index\": %d, \"x\": %d, \"y\": %d, \"width\": %d, "
                 "\"height\": %d, \"line_tops\": [%s], \"value_top\": %d, \"next_top\": %d}\n",
                 static_cast<int>(scenario.size()), scenario.data(), tag.layout_key.c_str(),
                 static_cast<int>(counts[tag.layout_key]++), static_cast<int>(area.x1), static_cast<int>(area.y1),
                 static_cast<int>(lv_area_get_width(&area)), static_cast<int>(lv_area_get_height(&area)), tops.c_str(),
                 static_cast<int>(value_top), static_cast<int>(next_top));
  }
  std::fclose(file);
}

// ---- Ink: where a label's lines draw ----

// Each line of a label's text (its explicit lines: the labels checked here never wrap on their own) as drawn: across
// from its alignment in the label's content box and its width, down from the glyphs' own boxes on its baseline.
std::vector<lv_area_t> get_ink_lines(lv_obj_t* label) {
  std::vector<lv_area_t> lines;
  if (!lv_obj_check_type(label, &lv_label_class)) return lines;
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const int32_t letter_space = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
  const int32_t line_space = lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
  const lv_text_align_t align = lv_obj_get_style_text_align(label, LV_PART_MAIN);
  lv_area_t content;
  lv_obj_get_content_coords(label, &content);
  const int32_t line_height = lv_font_get_line_height(font);
  const std::string text = lv_label_get_text(label);
  size_t start = 0;
  for (int32_t index = 0; start <= text.size(); ++index) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(start, end - start);
    start = end + 1;
    if (line.empty()) continue;
    const int32_t width = lv_text_get_width(line.c_str(), static_cast<uint32_t>(line.size()), font, letter_space);
    int32_t x = content.x1;
    if (align == LV_TEXT_ALIGN_CENTER) x = content.x1 + (lv_area_get_width(&content) - width) / 2;
    if (align == LV_TEXT_ALIGN_RIGHT) x = content.x2 + 1 - width;
    const int32_t baseline = content.y1 + index * (line_height + line_space) + line_height - font->base_line;
    int32_t top = baseline;
    int32_t bottom = baseline;
    for (uint32_t at = 0; at < line.size();) {
      const uint32_t letter = lv_text_encoded_next(line.c_str(), &at);
      lv_font_glyph_dsc_t glyph{};
      if (!lv_font_get_glyph_dsc(font, &glyph, letter, 0) || glyph.box_h == 0) continue;
      top = std::min(top, baseline - (glyph.box_h + glyph.ofs_y));
      bottom = std::max(bottom, baseline - glyph.ofs_y);
    }
    lines.push_back({x, top, x + width - 1, bottom});
    if (end == text.size()) break;
  }
  return lines;
}

// The ink of every text line and the box of every icon under obj, shown ones only.
void collect_ink(lv_obj_t* obj, std::vector<lv_area_t>* inks) {
  if (!is_shown(obj)) return;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->kind == Kind::icon) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    inks->push_back(area);
    return;
  }
  if (lv_obj_check_type(obj, &lv_label_class)) {
    for (const lv_area_t& line : get_ink_lines(obj)) inks->push_back(line);
    return;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_ink(lv_obj_get_child(obj, static_cast<int32_t>(index)), inks);
  }
}

// ---- 6. Centred labels (owner 2026-12-09: the tab bar's and the segmented control's labels showed left-aligned) ----

bool check_centred(std::string_view scenario, lv_obj_t* obj) {
  if (!is_shown(obj)) return true;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->is_centred) {
    std::vector<lv_area_t> inks;
    for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
      collect_ink(lv_obj_get_child(obj, static_cast<int32_t>(index)), &inks);
    }
    // One row: the inks side by side (an icon and its words), measured as one; rows above each other on their own.
    std::vector<lv_area_t> rows;
    for (const lv_area_t& ink : inks) {
      bool is_joined = false;
      for (lv_area_t& row : rows) {
        if (ink.y1 <= row.y2 && row.y1 <= ink.y2) {
          row = {std::min(row.x1, ink.x1), std::min(row.y1, ink.y1), std::max(row.x2, ink.x2), std::max(row.y2, ink.y2)};
          is_joined = true;
          break;
        }
      }
      if (!is_joined) rows.push_back(ink);
    }
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    for (const lv_area_t& row : rows) {
      const int32_t off2 = (row.x1 + row.x2) - (area.x1 + area.x2);  // twice the offset of the centres
      if (std::abs(off2) > 2 * kTolerancePx) {
        return fail(scenario, "centred: the ink at " + to_text(row) + " is " + std::to_string(off2 / 2) +
                                  " px off the middle of " + to_text(area));
      }
    }
    return true;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!check_centred(scenario, lv_obj_get_child(obj, static_cast<int32_t>(index)))) return false;
  }
  return true;
}

// ---- 7. The ring's lines clear its inner edge (owner 2026-12-09: "Imorgon 20:37" nearly touched it) ----

bool is_ring_key(const std::string& key) { return key == "ring" || key == "ring_two_lines" || key == "ring_3"; }

// The farthest inked pixel from the ring's centre inside its stroke's inner edge (inner), in a snapshot of the ring
// object and its children on a transparent image: measured on the pixels, so a digit's rounded corner counts as
// drawn, not as its box. at: where it is on the screen.
struct RingInk {
  double farthest = 0;
  lv_point_t at{};
};

std::optional<RingInk> measure_ring_ink(lv_obj_t* ring, double inner) {
  lv_draw_buf_t* image = lv_snapshot_take(ring, LV_COLOR_FORMAT_ARGB8888);
  if (image == nullptr) return std::nullopt;
  const int32_t width = static_cast<int32_t>(image->header.w);
  const int32_t height = static_cast<int32_t>(image->header.h);
  const double cx = width / 2.0;
  const double cy = height / 2.0;
  constexpr double kEdgeBlendPx = 1.5;  // the stroke's antialiased inner edge
  constexpr uint8_t kInkAlpha = 48;
  lv_area_t area;
  lv_obj_get_coords(ring, &area);
  RingInk ink;
  for (int32_t y = 0; y < height; ++y) {
    const auto* row = reinterpret_cast<const lv_color32_t*>(image->data + static_cast<size_t>(y) * image->header.stride);
    for (int32_t x = 0; x < width; ++x) {
      if (row[x].alpha < kInkAlpha) continue;
      const double distance = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
      if (distance >= inner - kEdgeBlendPx || distance <= ink.farthest) continue;
      ink.farthest = distance;
      ink.at = {area.x1 + x, area.y1 + y};
    }
  }
  lv_draw_buf_destroy(image);
  return ink;
}

// Hides obj's children from a snapshot without moving anything (opacity, not the hidden flag, which changes the layout);
// restore with the opacities it returns.
std::vector<lv_opa_t> set_children_clear(lv_obj_t* obj, const std::vector<lv_opa_t>* restore) {
  std::vector<lv_opa_t> was;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    was.push_back(lv_obj_get_style_opa(child, LV_PART_MAIN));
    lv_obj_set_style_opa(child, restore != nullptr ? (*restore)[index] : static_cast<lv_opa_t>(LV_OPA_TRANSP), 0);
  }
  return was;
}

bool check_ring_ink(std::string_view scenario, lv_obj_t* ring, double inner, Gap margin, const char* what) {
  const std::optional<RingInk> ink = measure_ring_ink(ring, inner);
  if (!ink) return fail(scenario, "the ring: no memory for its snapshot");
  const double allowed = inner - ui_kit::gap(margin);
  if (std::getenv("SIM_RING_DEBUG") != nullptr) {
    std::fprintf(stderr, "ring %.*s %s: ink reaches %.1f px of %.1f\n", static_cast<int>(scenario.size()),
                 scenario.data(), what, ink->farthest, allowed);
  }
  if (ink->farthest <= allowed) return true;
  return fail(scenario, std::string("the ring: ") + what + " at x " + std::to_string(ink->at.x) + ", y " +
                            std::to_string(ink->at.y) + " reaches " + std::to_string(ink->farthest) +
                            " px from its centre, past " + std::to_string(allowed) + " (the stroke's inner edge less " +
                            get_gap_name(margin) + ")");
}

// Every line in the ring ("Gå om", "min", what changed, the planned day and time) stays Gap::columns inside the
// stroke's inner edge, the value (the digits, "Gå nu", a long countdown) Gap::in_group: two snapshots, the first
// with the value hidden.
bool check_ring_clearance(std::string_view scenario, lv_obj_t* obj) {
  if (!is_shown(obj)) return true;
  const Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && is_ring_key(tag->layout_key)) {
    const double inner = lv_obj_get_width(obj) / 2.0 - ui_kit::size(ui_kit::Size::ring_stroke);
    lv_obj_t* value = find_tagged(obj, [](const Tag& t) { return t.kind == Kind::value_box; });
    std::vector<lv_opa_t> was;
    if (value != nullptr) was = set_children_clear(value, nullptr);
    const bool are_lines_clear = check_ring_ink(scenario, obj, inner, Gap::columns, "a line");
    if (value != nullptr) set_children_clear(value, &was);
    return are_lines_clear && check_ring_ink(scenario, obj, inner, Gap::in_group, "the value");
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!check_ring_clearance(scenario, lv_obj_get_child(obj, static_cast<int32_t>(index)))) return false;
  }
  return true;
}

// The open alert when there is one (a full-screen floating box over the page), else the screen.
lv_obj_t* get_top_root(lv_obj_t* screen) {
  for (int32_t index = static_cast<int32_t>(lv_obj_get_child_count(screen)) - 1; index >= 0; --index) {
    lv_obj_t* child = lv_obj_get_child(screen, index);
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || !lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING)) continue;
    if (lv_obj_get_width(child) >= kScreenPx && lv_obj_get_height(child) >= kScreenPx) return child;
  }
  return screen;
}

}  // namespace

void check_layout_system(std::string_view scenario_name) {
  lv_obj_t* screen = lv_screen_active();
  ui_kit::settle_layout(screen);
  lv_obj_t* root = get_top_root(screen);
  record_layouts(scenario_name, screen);
  if (!check_line_boxes(scenario_name, root)) return;
  if (!check_tagged_containers(scenario_name, root)) return;
  if (!check_gaps(scenario_name, root)) return;
  if (!check_h1(scenario_name, root)) return;
  if (!check_space_bar(scenario_name, root)) return;
  if (!check_centred(scenario_name, root)) return;
  // Every line inside a ring keeps clear of its inner edge.
  check_ring_clearance(scenario_name, root);
}

}  // namespace sim
