// text_line: one line of parts, each in its tone (and role) (an LVGL span group) that ends in "…" when it is too long.
//
// LVGL 9.2's span group wraps a part that doesn't fit to a second line and, with one line allowed, hides it without
// a "…". So the line keeps its parts and lays the spans out again whenever its size changes, cutting the text itself
// to the width and adding the "…".
#include <algorithm>
#include <string>
#include <vector>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr const char* kEllipsis = "…";

int32_t get_text_width(const std::string& text, Role type) { return text_width(type, text); }

// The longest start of text (whole UTF-8 characters) no wider than max_width.
std::string cut_to_width(const std::string& text, Role type, int32_t max_width) {
  std::size_t end = 0;
  for (std::size_t next = 0; next < text.size();) {
    std::size_t step = 1;
    while (next + step < text.size() && (static_cast<unsigned char>(text[next + step]) & 0xC0) == 0x80) ++step;
    if (get_text_width(text.substr(0, next + step), type) > max_width) break;
    next += step;
    end = next;
  }
  return text.substr(0, end);
}

const lv_font_t* get_font(Role role) {
  switch (role) {
    case Role::title:
    case Role::trip_strip:
      return &font_headline;
    case Role::heading:
    case Role::compact_value:
      return &font_title2;
    case Role::caption:
      return &font_footnote;
    case Role::big_value:
      return &font_countdown;
    case Role::big_countdown_value:
      return &font_countdown_large;
    case Role::row_value:
      return &font_countdown_row;
    case Role::row_word:
      return &font_row_word;
    case Role::ring_word:
      return &font_ring_word;
    case Role::ring_text:
      return &font_ring_text;
    case Role::ring_state:
      return &font_ring_state;
    default:
      return &font_body;
  }
}

// The role's letter spacing (roles.cpp): the countdown digits are tracked tighter, and text_width measures them so.
int32_t get_letter_space(Role role) {
  switch (role) {
    case Role::big_value:
    case Role::row_value:
    case Role::row_word:
      return -2;
    case Role::big_countdown_value:
    case Role::ring_word:
      return -4;
    default:
      return 0;
  }
}

struct StoredLine {
  std::vector<TextPart> parts;
  Role type;  // the line's role, for parts without their own
};

void add_span(lv_obj_t* line, const StoredLine& stored, const TextPart& part, const std::string& text) {
  lv_span_t* span = lv_spangroup_new_span(line);
  lv_span_set_text(span, text.c_str());
  lv_style_t* style = lv_span_get_style(span);
  const Role role = part.role.value_or(stored.type);
  lv_style_set_text_color(style, text_color(role, part.tone));
  if (part.role) {
    lv_style_set_text_font(style, get_font(*part.role));
    lv_style_set_text_letter_space(style, get_letter_space(*part.role));
  }
  if (part.is_struck) lv_style_set_text_decor(style, LV_TEXT_DECOR_STRIKETHROUGH);
}

// Lays the parts out as spans, cut with "…" to the line's width when it has one.
void lay_out(lv_obj_t* line, const StoredLine& stored) {
  const std::vector<TextPart>& parts = stored.parts;
  while (lv_span_t* span = lv_spangroup_get_child(line, 0)) lv_spangroup_delete_span(line, span);
  const bool has_fixed_width = lv_spangroup_get_mode(line) == LV_SPAN_MODE_FIXED;
  const int32_t max_width = has_fixed_width ? lv_obj_get_content_width(line) : INT32_MAX;
  const auto type_of = [&stored](const TextPart& part) { return part.role.value_or(stored.type); };
  int32_t used = 0;
  for (std::size_t index = 0; index < parts.size(); ++index) {
    const TextPart& part = parts[index];
    if (part.text.empty()) continue;
    const Role type = type_of(part);
    const int32_t width = get_text_width(part.text, type);
    int32_t rest = 0;  // what the parts after this one need
    for (std::size_t later = index + 1; later < parts.size(); ++later) {
      rest += get_text_width(parts[later].text, type_of(parts[later]));
    }
    if (used + width + rest <= max_width) {
      add_span(line, stored, part, part.text);
      used += width;
      continue;
    }
    if (used + width <= max_width && max_width - used - width >= get_text_width(kEllipsis, type)) {
      add_span(line, stored, part, part.text);  // fits, but the rest doesn't: the "…" goes after this part
      used += width;
      continue;
    }
    const int32_t room = max_width - used - get_text_width(kEllipsis, type);
    std::string cut = cut_to_width(part.text, type, std::max<int32_t>(room, 0));
    while (!cut.empty() && cut.back() == ' ') cut.pop_back();
    add_span(line, stored, part, cut + kEllipsis);
    break;
  }
  lv_spangroup_refr_mode(line);
}

}  // namespace

lv_obj_t* text_line(lv_obj_t* parent, Role role, std::span<const TextPart> parts, TextLineWidth width) {
  lv_obj_t* line = lv_spangroup_create(parent);
  lv_obj_remove_style_all(line);
  lv_obj_remove_flag(line, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_style_text_font(line, get_font(role), 0);
  lv_obj_set_style_text_letter_space(line, get_letter_space(role), 0);
  lv_obj_set_style_text_color(line, text_color(role, Tone::normal), 0);
  lv_spangroup_set_mode(line, width == TextLineWidth::fill ? LV_SPAN_MODE_FIXED : LV_SPAN_MODE_EXPAND);
  lv_spangroup_set_max_lines(line, 1);
  // The line box of the tallest role in it, the tallest font's line centred in it; the parts share its baseline.
  Role tallest = role;
  for (const TextPart& part : parts) {
    if (part.role && line_box(*part.role) > line_box(tallest)) tallest = *part.role;
  }
  int32_t font_height = lv_font_get_line_height(get_font(role));
  for (const TextPart& part : parts) {
    if (part.role) font_height = std::max(font_height, lv_font_get_line_height(get_font(*part.role)));
  }
  const int32_t pad_top = std::max<int32_t>(0, (line_box(tallest) - font_height) / 2);
  lv_obj_set_style_pad_top(line, pad_top, 0);
  lv_obj_set_style_pad_bottom(line, std::max<int32_t>(0, line_box(tallest) - font_height - pad_top), 0);
  lv_obj_set_height(line, line_box(tallest));
  if (width == TextLineWidth::fill) lv_obj_set_width(line, LV_PCT(100));
  tags::tag(line, tags::Kind::text).role = tallest;

  auto* stored = new StoredLine{{parts.begin(), parts.end()}, role};
  lv_obj_set_user_data(line, stored);  // for update_text_line
  lay_out(line, *stored);
  internal::on_event(line, LV_EVENT_SIZE_CHANGED, [line, stored](lv_event_t*) { lay_out(line, *stored); });
  internal::on_event(line, LV_EVENT_DELETE, [stored](lv_event_t*) { delete stored; });
  return line;
}

bool update_text_line(lv_obj_t* line, std::span<const TextPart> parts) {
  auto* stored = lv_obj_check_type(line, &lv_spangroup_class) ? static_cast<StoredLine*>(lv_obj_get_user_data(line))
                                                              : nullptr;
  if (stored == nullptr) return false;
  if (stored->parts.size() != parts.size()) {
    // Another number of parts in the line's own role (a delay's struck time coming or going, Task 36): the line box
    // is the role's either way, so the spans are laid out again in place. A part in a role of its own may change it.
    const auto has_own_role = [](const TextPart& part) { return part.role.has_value(); };
    if (std::ranges::any_of(stored->parts, has_own_role) || std::ranges::any_of(parts, has_own_role)) return false;
    stored->parts.assign(parts.begin(), parts.end());
    lay_out(line, *stored);
    return true;
  }
  bool is_same = true;
  for (std::size_t index = 0; index < parts.size(); ++index) {
    const TextPart& have = stored->parts[index];
    const TextPart& want = parts[index];
    if (have.role != want.role) return false;
    is_same = is_same && have.text == want.text && have.tone == want.tone && have.is_struck == want.is_struck;
  }
  if (is_same) return true;  // never set a text to the value it has (rendering.md)
  stored->parts.assign(parts.begin(), parts.end());
  lay_out(line, *stored);
  return true;
}

}  // namespace ui_kit
