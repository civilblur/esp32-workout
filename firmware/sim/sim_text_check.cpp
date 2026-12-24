#include "sim_text_check.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "lvgl.h"
#include "sim_display.h"
#include "src/misc/lv_area_private.h"
#include "src/misc/lv_text_private.h"
#include "src/widgets/label/lv_label_private.h"
#include "src/widgets/span/lv_span_private.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

constexpr int32_t kAlignTolerancePx = 1;
constexpr uint32_t kDotEndNone = 0xFFFFFFFF;  // lv_label.c's LV_LABEL_DOT_END_INV: not cut with "…"

struct Text {
  lv_obj_t* obj = nullptr;
  lv_area_t box{};       // where the text's lines are, clipped to what its ancestors show
  int32_t baseline = 0;  // the first line's baseline
  bool is_one_line = true;
  int32_t line_height = 0;
  int32_t line_top = 0;  // the first line's top, before clipping
  bool is_clipped = false;  // partly scrolled out of view: its edges say nothing about alignment
};

std::string to_text(const lv_area_t& area) {
  return "x " + std::to_string(area.x1) + ".." + std::to_string(area.x2) + ", y " + std::to_string(area.y1) + ".." +
         std::to_string(area.y2);
}

std::string get_shown_text(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_label_class)) return lv_label_get_text(obj);
  std::string text;
  for (uint32_t index = 0; index < lv_spangroup_get_span_count(obj); ++index) {
    const lv_span_t* span = lv_spangroup_get_child(obj, static_cast<int32_t>(index));
    if (span->txt != nullptr) text += span->txt;
  }
  return text;
}

std::string describe(lv_obj_t* obj) { return "\"" + get_shown_text(obj) + "\""; }

bool is_text(lv_obj_t* obj) {
  return lv_obj_check_type(obj, &lv_label_class) || lv_obj_check_type(obj, &lv_spangroup_class);
}

bool is_sl_text(lv_obj_t* obj) {
  for (lv_obj_t* at = obj; at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_has_flag(at, ui_kit::kSlTextFlag)) return true;
  }
  return false;
}

bool is_in_textarea(lv_obj_t* obj) {
  for (lv_obj_t* at = lv_obj_get_parent(obj); at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_check_type(at, &lv_textarea_class)) return true;
  }
  return false;
}

// The box of the text's lines inside obj (its alignment applied), before clipping.
lv_area_t get_text_box(lv_obj_t* obj, int32_t* line_count, int32_t* line_height) {
  lv_area_t content;
  lv_obj_get_content_coords(obj, &content);
  const int32_t width = lv_area_get_width(&content);
  lv_point_t size{};
  int32_t one_line_height = 0;
  if (lv_obj_check_type(obj, &lv_label_class)) {
    const lv_font_t* font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
    const lv_label_long_mode_t mode = lv_label_get_long_mode(obj);
    const bool is_wrapping = mode == LV_LABEL_LONG_WRAP || mode == LV_LABEL_LONG_DOT || mode == LV_LABEL_LONG_CLIP;
    lv_text_get_size(&size, lv_label_get_text(obj), font, lv_obj_get_style_text_letter_space(obj, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(obj, LV_PART_MAIN), is_wrapping ? width : LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    one_line_height = lv_font_get_line_height(font);
  } else {
    size.x = static_cast<int32_t>(lv_spangroup_get_expand_width(obj, 0));
    size.x = std::min(size.x, width);
    size.y = lv_spangroup_get_expand_height(obj, width);
    one_line_height = lv_spangroup_get_max_line_height(obj);
  }
  *line_height = one_line_height;
  *line_count = one_line_height > 0 ? std::max<int32_t>(1, (size.y + one_line_height / 2) / one_line_height) : 1;
  lv_area_t box = content;
  const lv_text_align_t align = lv_obj_get_style_text_align(obj, LV_PART_MAIN);
  const int32_t text_width = std::min(size.x, width);
  if (align == LV_TEXT_ALIGN_CENTER) {
    box.x1 = content.x1 + (width - text_width) / 2;
  } else if (align == LV_TEXT_ALIGN_RIGHT) {
    box.x1 = content.x2 - text_width + 1;
  }
  box.x2 = box.x1 + text_width - 1;
  box.y2 = box.y1 + std::min(size.y, lv_area_get_height(&content)) - 1;
  // An icon trimmed to its ink (narrower than its icon box: ui_kit::make_inked_icon, the route's line chips; owner
  // 2026-12-10, gaps between what is drawn): its box across is the glyph's drawn box, not its advance.
  const ui_kit::tags::Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->kind == ui_kit::tags::Kind::icon && lv_obj_check_type(obj, &lv_label_class) &&
      lv_obj_get_width(obj) < tag->icon_px) {
    const char* text = lv_label_get_text(obj);
    uint32_t index = 0;
    const uint32_t letter = lv_text_encoded_next(text, &index);
    lv_font_glyph_dsc_t glyph{};
    if (lv_font_get_glyph_dsc(lv_obj_get_style_text_font(obj, LV_PART_MAIN), &glyph, letter, 0) && glyph.box_w > 0) {
      box.x1 = content.x1 + glyph.ofs_x;
      box.x2 = box.x1 + glyph.box_w - 1;
    }
  }
  return box;
}

int32_t get_baseline(lv_obj_t* obj, const lv_area_t& box) {
  const lv_font_t* font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
  if (lv_obj_check_type(obj, &lv_spangroup_class)) {
    return box.y1 + lv_spangroup_get_max_line_height(obj) - font->base_line;  // the spans share one baseline
  }
  return box.y1 + font->line_height - font->base_line;
}

// Clips box to every ancestor (scrolled out of view: nothing left). Returns false when nothing is left.
bool clip_to_ancestors(lv_obj_t* obj, lv_area_t* box) {
  for (lv_obj_t* at = lv_obj_get_parent(obj); at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_has_flag(at, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) continue;
    lv_area_t coords;
    lv_obj_get_coords(at, &coords);
    if (!lv_area_intersect(box, box, &coords)) return false;
  }
  return true;
}

bool is_skipped_subtree(lv_obj_t* obj) {
  // A wheel's rows and the keyboard's keys are drawn by their widget, not as labels we lay out.
  return lv_obj_check_type(obj, &lv_roller_class) || lv_obj_check_type(obj, &lv_buttonmatrix_class);
}

void collect(lv_obj_t* obj, std::vector<Text>* texts) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) || is_skipped_subtree(obj)) return;
  if (lv_obj_get_style_opa_recursive(obj, LV_PART_MAIN) == LV_OPA_TRANSP) return;
  if (is_text(obj)) {
    if (get_shown_text(obj).empty()) return;
    int32_t line_count = 1;
    int32_t line_height = 0;
    Text text{obj, get_text_box(obj, &line_count, &line_height), 0, true, line_height};
    text.is_one_line = line_count == 1;
    text.baseline = get_baseline(obj, text.box);
    text.line_top = text.box.y1;
    const lv_area_t whole = text.box;
    if (clip_to_ancestors(obj, &text.box)) {
      text.is_clipped = whole.y1 != text.box.y1 || whole.y2 != text.box.y2 || whole.x1 != text.box.x1 ||
                        whole.x2 != text.box.x2;
      texts->push_back(text);
    }
    return;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect(lv_obj_get_child(obj, static_cast<int32_t>(index)), texts);
  }
}

int32_t get_overlap(int32_t a1, int32_t a2, int32_t b1, int32_t b2) { return std::min(a2, b2) - std::max(a1, b1) + 1; }

// Side by side: their lines overlap by at least a third of the shorter one's height.
bool is_side_by_side(const lv_area_t& a, const lv_area_t& b) {
  const int32_t shorter = std::min(lv_area_get_height(&a), lv_area_get_height(&b));
  return get_overlap(a.y1, a.y2, b.y1, b.y2) * 3 >= shorter;
}

bool fail(std::string_view scenario, const std::string& reason) {
  set_sim_scenario_failed(std::string(scenario) + " text: " + reason);
  return false;
}

bool check_gaps(std::string_view scenario, const std::vector<Text>& texts) {
  for (size_t i = 0; i < texts.size(); ++i) {
    for (size_t j = i + 1; j < texts.size(); ++j) {
      const lv_area_t& a = texts[i].box;
      const lv_area_t& b = texts[j].box;
      const int32_t across = get_overlap(a.x1, a.x2, b.x1, b.x2);
      const int32_t down = get_overlap(a.y1, a.y2, b.y1, b.y2);
      if (across > 0 && down > 0) {
        return fail(scenario, describe(texts[i].obj) + " at " + to_text(a) + " cuts into " + describe(texts[j].obj) +
                                  " at " + to_text(b));
      }
      if (is_side_by_side(a, b) && -across < ui_kit::kSpace4) {
        return fail(scenario, describe(texts[i].obj) + " and " + describe(texts[j].obj) + " are " +
                                  std::to_string(-across) + " px apart side by side (at least " +
                                  std::to_string(ui_kit::kSpace4) + ")");
      }
    }
  }
  return true;
}

bool is_closing_punctuation(const char* at) {
  static constexpr const char* kClosing[] = {"。", "，", "、", "；", "：", "？", "！", "）", "」", "』", "》", "〉", "…"};
  return std::any_of(std::begin(kClosing), std::end(kClosing),
                     [at](const char* mark) { return std::string_view(at).starts_with(mark); });
}

bool check_fit(std::string_view scenario, const Text& text) {
  lv_obj_t* obj = text.obj;
  if (is_in_textarea(obj) || is_sl_text(obj)) return true;  // a field scrolls its text; SL text may be cut with "…"
  lv_area_t content;
  lv_obj_get_content_coords(obj, &content);
  if (lv_obj_check_type(obj, &lv_label_class)) {
    const auto* label = reinterpret_cast<const lv_label_t*>(obj);
    if ((label->long_mode == LV_LABEL_LONG_DOT && label->dot_end != kDotEndNone) || ui_kit::is_cut(obj)) {
      return fail(scenario, describe(obj) + " is cut with \"…\" (interface text must fit)");
    }
    const lv_font_t* font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
    const int32_t letter_space = lv_obj_get_style_text_letter_space(obj, LV_PART_MAIN);
    const int32_t width = lv_area_get_width(&content);
    lv_point_t size{};
    const bool is_wrapping = label->long_mode != LV_LABEL_LONG_SCROLL &&
                             label->long_mode != LV_LABEL_LONG_SCROLL_CIRCULAR;
    lv_text_get_size(&size, lv_label_get_text(obj), font, letter_space,
                     lv_obj_get_style_text_line_space(obj, LV_PART_MAIN), is_wrapping ? width : LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    if (size.y > lv_area_get_height(&content) + 1 || (!is_wrapping && size.x > width + 1)) {
      return fail(scenario, describe(obj) + " needs " + std::to_string(size.x) + " x " + std::to_string(size.y) +
                                " px but its box is " + std::to_string(width) + " x " +
                                std::to_string(lv_area_get_height(&content)));
    }
    // A wrapped line never starts with closing punctuation: "網絡" then "。" alone on the next line.
    const char* line = lv_label_get_text(obj);
    bool is_first = true;
    while (*line != '\0') {
      if (!is_first && is_closing_punctuation(line)) {
        return fail(scenario, describe(obj) + " wraps a line that starts with closing punctuation");
      }
      const uint32_t length = lv_text_get_next_line(line, font, letter_space, width, nullptr, LV_TEXT_FLAG_NONE);
      if (length == 0) break;
      line += length;
      if (*line == '\n') ++line;
      is_first = false;
    }
    return true;
  }
  const auto expand_width = static_cast<int32_t>(lv_spangroup_get_expand_width(obj, 0));
  if (lv_spangroup_get_max_lines(obj) == 1 && expand_width > lv_area_get_width(&content) + 1) {
    return fail(scenario, describe(obj) + " needs " + std::to_string(expand_width) + " px on one line but has " +
                              std::to_string(lv_area_get_width(&content)));
  }
  return true;
}

// The texts inside obj (not hidden, not scrolled away): their union, the top one and the bottom one.
struct TextGroup {
  lv_area_t area{};
  const Text* top = nullptr;
  const Text* bottom = nullptr;
  bool is_clipped = false;
};

bool get_text_union(lv_obj_t* obj, const std::vector<Text>& texts, TextGroup* group) {
  bool has_any = false;
  lv_area_t* area = &group->area;
  for (const Text& text : texts) {
    bool is_inside = false;
    for (lv_obj_t* at = text.obj; at != nullptr; at = lv_obj_get_parent(at)) {
      if (at == obj) {
        is_inside = true;
        break;
      }
    }
    if (!is_inside) continue;
    if (!has_any) {
      *area = text.box;
    } else {
      area->x1 = std::min(area->x1, text.box.x1);
      area->y1 = std::min(area->y1, text.box.y1);
      area->x2 = std::max(area->x2, text.box.x2);
      area->y2 = std::max(area->y2, text.box.y2);
    }
    has_any = true;
    group->is_clipped = group->is_clipped || text.is_clipped;
    if (group->top == nullptr || text.box.y1 < group->top->box.y1) group->top = &text;
    if (group->bottom == nullptr || text.box.y2 > group->bottom->box.y2) group->bottom = &text;
  }
  return has_any;
}

bool is_flex(lv_obj_t* obj, lv_flex_flow_t flow) {
  return lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_FLEX &&
         lv_obj_get_style_flex_flow(obj, LV_PART_MAIN) == flow;
}

int32_t get_first_line_middle2(const Text& text) { return 2 * text.line_top + text.line_height; }  // doubled

// Rule 3a: the children of one flex row that hold text sit in line: the same vertical centre, or the same baseline
// (their first lines, or their last lines: a caption under an icon), or their first lines' middles (an icon beside
// the first line of a wrapped text).
bool check_row_alignment(std::string_view scenario, lv_obj_t* row, const std::vector<Text>& texts) {
  std::vector<TextGroup> items;
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING)) continue;
    // A drawn picture (the art) is not aligned by the words on it: its label is part of the picture.
    const ui_kit::tags::Tag* tag = ui_kit::tags::get_tag(child);
    if (tag != nullptr && tag->kind == ui_kit::tags::Kind::icon && !lv_obj_check_type(child, &lv_label_class)) continue;
    TextGroup item;
    if (get_text_union(child, texts, &item)) items.push_back(item);
  }
  const auto is_near = [](int32_t a, int32_t b, int32_t tolerance) { return std::abs(a - b) <= tolerance; };
  for (size_t i = 1; i < items.size(); ++i) {
    const TextGroup& a = items[i - 1];
    const TextGroup& b = items[i];
    if (!is_side_by_side(a.area, b.area) || a.is_clipped || b.is_clipped) continue;
    if (is_near(a.area.y1 + a.area.y2, b.area.y1 + b.area.y2, 2 * kAlignTolerancePx) ||
        is_near(a.top->baseline, b.top->baseline, kAlignTolerancePx) ||
        is_near(a.bottom->baseline, b.bottom->baseline, kAlignTolerancePx) ||
        is_near(get_first_line_middle2(*a.top), get_first_line_middle2(*b.top), 2 * kAlignTolerancePx)) {
      continue;
    }
    return fail(scenario, "side by side in a row, " + to_text(a.area) + " and " + to_text(b.area) +
                              " share neither their centre nor their baseline (baselines " +
                              std::to_string(a.top->baseline) + "/" + std::to_string(a.bottom->baseline) + " and " +
                              std::to_string(b.top->baseline) + "/" + std::to_string(b.bottom->baseline) + ")");
  }
  return true;
}

// The left edge of what obj shows: the leftmost edge of its visible leaves (a label, an icon, a line badge's dot), so a
// row that starts with a badge lines up by its dot.
int32_t get_shown_left(lv_obj_t* obj) {
  if (lv_obj_get_child_count(obj) == 0 || is_text(obj)) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    if (!is_text(obj)) return area.x1;
    int32_t line_count = 0, line_height = 0;
    return get_text_box(obj, &line_count, &line_height).x1;
  }
  int32_t left = LV_COORD_MAX;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
    left = std::min(left, get_shown_left(child));
  }
  return left;
}

// Rule 3b: in a grouped list, the rows' titles (their leftmost shown part) share their left edge, and the values right before a chevron share
// their right edge.
bool check_list_edges(std::string_view scenario, lv_obj_t* column, const std::vector<Text>& texts) {
  std::vector<std::pair<int32_t, std::string>> lefts, rights;
  for (uint32_t index = 0; index < lv_obj_get_child_count(column); ++index) {
    lv_obj_t* row = lv_obj_get_child(column, static_cast<int32_t>(index));
    if (lv_obj_has_flag(row, LV_OBJ_FLAG_HIDDEN) || !is_flex(row, LV_FLEX_FLOW_ROW)) continue;
    const uint32_t count = lv_obj_get_child_count(row);
    if (count == 0) continue;
    TextGroup group;
    lv_obj_t* first = lv_obj_get_child(row, 0);
    if (!is_text(first) && lv_obj_get_child_count(first) == 0) continue;  // a badge or an icon first: no title edge
    if (get_text_union(first, texts, &group) && !group.is_clipped) {
      lefts.emplace_back(get_shown_left(first), describe(group.top->obj));
    }
    lv_obj_t* last = lv_obj_get_child(row, static_cast<int32_t>(count - 1));
    lv_obj_t* value = count >= 2 ? lv_obj_get_child(row, static_cast<int32_t>(count - 2)) : nullptr;
    const bool has_value = lv_obj_check_type(last, &lv_line_class) && value != nullptr && value != first &&
                           lv_obj_get_style_flex_grow(value, LV_PART_MAIN) == 0;  // the title column grows
    TextGroup value_group;
    if (has_value && get_text_union(value, texts, &value_group) && !value_group.is_clipped) {
      rights.emplace_back(value_group.area.x2, describe(value_group.top->obj));
    }
  }
  for (const auto* edges : {&lefts, &rights}) {
    for (size_t i = 1; i < edges->size(); ++i) {
      if (std::abs((*edges)[i].first - edges->front().first) > kAlignTolerancePx) {
        return fail(scenario, std::string(edges == &lefts ? "left" : "right") + " edges in one list differ: " +
                                  edges->front().second + " at x " + std::to_string(edges->front().first) + ", " +
                                  (*edges)[i].second + " at x " + std::to_string((*edges)[i].first));
      }
    }
  }
  return true;
}

// The top of what obj shows: the highest top edge of its visible leaves (a label, a bar, a dot), so padding or a
// shift inside a column counts.
bool get_shown_top(lv_obj_t* obj, int32_t* top) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return false;
  const uint32_t count = lv_obj_get_child_count(obj);
  if (count == 0 || is_text(obj)) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    *top = area.y1;
    return true;
  }
  bool has_any = false;
  for (uint32_t index = 0; index < count; ++index) {
    int32_t child_top = 0;
    if (get_shown_top(lv_obj_get_child(obj, static_cast<int32_t>(index)), &child_top)) {
      *top = has_any ? std::min(*top, child_top) : child_top;
      has_any = true;
    }
  }
  return has_any;
}

// Rule 4a: the columns of a top-aligned row (ui_kit::kTopAlignedFlag) start at one top edge (±1 px).
bool check_top_aligned(std::string_view scenario, lv_obj_t* row) {
  bool has_first = false;
  int32_t first_top = 0;
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING)) continue;
    int32_t top = 0;
    if (!get_shown_top(child, &top)) continue;
    if (!has_first) {
      first_top = top;
      has_first = true;
    } else if (std::abs(top - first_top) > kAlignTolerancePx) {
      return fail(scenario, "top-aligned columns start at y " + std::to_string(first_top) + " and y " +
                                std::to_string(top) + " (" + std::to_string(top - first_top) + " px apart)");
    }
  }
  return true;
}

// Rule 4b: every text in a countdown's slot (ui_kit::kCountdownSlotFlag: the words above the digits, the digits, the
// unit under them) is
// centred on the slot (±1 px), so the digits stay put when the number changes and the unit sits under them.
bool check_slot_centres(std::string_view scenario, lv_obj_t* slot, const std::vector<Text>& texts) {
  lv_area_t area;
  lv_obj_get_coords(slot, &area);
  const int32_t slot_centre2 = area.x1 + area.x2;  // doubled
  for (const Text& text : texts) {
    bool is_inside = false;
    for (lv_obj_t* at = text.obj; at != nullptr && !is_inside; at = lv_obj_get_parent(at)) is_inside = at == slot;
    if (!is_inside) continue;
    const int32_t text_centre2 = text.box.x1 + text.box.x2;
    if (std::abs(text_centre2 - slot_centre2) > 2 * kAlignTolerancePx) {
      return fail(scenario, describe(text.obj) + " is " + std::to_string((text_centre2 - slot_centre2) / 2.0) +
                                " px off its countdown slot's centre (slot x " + std::to_string(area.x1) + ".." +
                                std::to_string(area.x2) + ", text x " + std::to_string(text.box.x1) + ".." +
                                std::to_string(text.box.x2) + ")");
    }
  }
  return true;
}

bool check_alignment(std::string_view scenario, lv_obj_t* obj, const std::vector<Text>& texts) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) || is_skipped_subtree(obj) || is_text(obj)) return true;
  // A top-aligned row lines its columns up by their tops (rule 4a), not by their centres or baselines (rule 3a).
  if (lv_obj_has_flag(obj, ui_kit::kTopAlignedFlag)) {
    if (!check_top_aligned(scenario, obj)) return false;
  } else if (is_flex(obj, LV_FLEX_FLOW_ROW) && !check_row_alignment(scenario, obj, texts)) {
    return false;
  }
  if (lv_obj_has_flag(obj, ui_kit::kCountdownSlotFlag) && !check_slot_centres(scenario, obj, texts)) return false;
  if (lv_obj_has_flag(obj, ui_kit::kGroupedListFlag) && !check_list_edges(scenario, obj, texts)) return false;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (!check_alignment(scenario, lv_obj_get_child(obj, static_cast<int32_t>(index)), texts)) return false;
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

bool is_inside(lv_obj_t* obj, lv_obj_t* ancestor) {
  for (lv_obj_t* at = obj; at != nullptr; at = lv_obj_get_parent(at)) {
    if (at == ancestor) return true;
  }
  return false;
}

// The opaque floating layers over a list (a pinned section header, ui_kit::make_sticky_headers): visible, FLOATING,
// a covering background.
void collect_layers(lv_obj_t* obj, std::vector<lv_obj_t*>* layers) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_FLOATING) && lv_obj_get_parent(obj) != nullptr &&
      lv_obj_get_style_bg_opa(obj, LV_PART_MAIN) == LV_OPA_COVER &&
      lv_obj_get_width(obj) < kScreenPx * 2) {
    layers->push_back(obj);
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_layers(lv_obj_get_child(obj, static_cast<int32_t>(index)), layers);
  }
}

// A text an opaque floating layer covers (its parent's earlier rows passing under a pinned header) shows only below
// the layer: the covered part is hidden, not overlapping; covered whole, it is left out.
void hide_under_layers(lv_obj_t* root, std::vector<Text>* texts) {
  std::vector<lv_obj_t*> layers;
  collect_layers(root, &layers);
  for (lv_obj_t* layer : layers) {
    lv_area_t cover;
    lv_obj_get_coords(layer, &cover);
    lv_obj_t* parent = lv_obj_get_parent(layer);
    std::erase_if(*texts, [&](Text& text) {
      if (is_inside(text.obj, layer) || !is_inside(text.obj, parent)) return false;
      lv_area_t& box = text.box;
      if (box.x1 < cover.x1 || box.x2 > cover.x2 || box.y2 < cover.y1 || box.y1 > cover.y2) return false;
      if (box.y1 >= cover.y1 && box.y2 <= cover.y2) return true;  // under it whole
      if (box.y1 >= cover.y1) box.y1 = cover.y2 + 1;             // its top under the layer
      else if (box.y2 <= cover.y2) box.y2 = cover.y1 - 1;        // its bottom under the layer
      return false;
    });
  }
}

}  // namespace

void check_text_layout(std::string_view scenario_name) {
  lv_obj_t* root = get_top_root(lv_screen_active());
  std::vector<Text> texts;
  collect(root, &texts);
  hide_under_layers(root, &texts);
  if (const char* debug = std::getenv("SIM_TEXT_DEBUG"); debug != nullptr) {
    for (const Text& text : texts) {
      std::fprintf(stderr, "text %s %s baseline %d\n", describe(text.obj).c_str(), to_text(text.box).c_str(),
                   static_cast<int>(text.baseline));
    }
  }
  if (!check_gaps(scenario_name, texts)) return;
  for (const Text& text : texts) {
    if (!check_fit(scenario_name, text)) return;
  }
  check_alignment(scenario_name, root, texts);
}

}  // namespace sim
