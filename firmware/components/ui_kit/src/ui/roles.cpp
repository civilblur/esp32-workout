// The layout system's one role map (docs/superpowers/specs/2026-12-03-layout-system.md, sections 1, 2 and 4): every
// type role to its font, line box and colour, every spacing role to its pixels, and the containers and value blocks
// built from them. The only place outside the token headers and ui_kit's widgets where a font or a pixel value is
// named (tools/check_roles.py).
#include "ui_kit/roles.h"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "copy/copy.h"
#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/text_fit.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// iOS Dynamic Type "Large" × 1.2 (spec section 1). The line box is the role's line height; LVGL gives a label its
// font's own height, so a label gets the difference as padding, half above and half below.
struct RoleStyle {
  const lv_font_t* font;
  int32_t line_box;
  int32_t letter_space;
};

enum class RoleColor { label, secondary, countdown, accent };

RoleStyle get_style(Role role) {
  switch (role) {
    case Role::title:
    case Role::trip_strip:
      return {&font_headline, 26, 0};
    case Role::heading:
    case Role::compact_value:
      return {&font_title2, 34, 0};
    case Role::date_line:
    case Role::body:
    case Role::quiet:
    case Role::countdown_word:
    case Role::button:
      return {&font_body, 26, 0};
    case Role::caption:
      return {&font_footnote, 22, 0};
    case Role::big_value:
      return {&font_countdown, 50, -2};
    case Role::big_countdown_value:
      return {&font_countdown_large, 108, -4};
    case Role::row_value:  // two heading lines (68) less the caption word above it (22); the font's line is 45
      return {&font_countdown_row, 46, -2};
    case Role::row_word:  // the row value's face and size; its line (57) holds the ring of "å" and the Chinese descent
      return {&font_row_word, 57, -2};
    case Role::ring_word:  // the ring number's face and size; its line (131) holds the ring of "å" and the Chinese
      return {&font_ring_word, 131, -4};
    case Role::ring_text:
      return {&font_ring_text, 64, 0};
    case Role::ring_state:
      return {&font_ring_state, 52, 0};
    case Role::reading:  // a comfortable 1.5 line for a whole text
      return {&font_body, 30, 0};
  }
  return {&font_body, 26, 0};
}

RoleColor get_role_color(Role role) {
  switch (role) {
    case Role::quiet:
    case Role::caption:
    case Role::countdown_word:
      return RoleColor::secondary;
    case Role::big_value:
    case Role::compact_value:
    case Role::big_countdown_value:
    case Role::row_value:
    case Role::row_word:
    case Role::ring_word:
    case Role::ring_text:
    case Role::ring_state:
      return RoleColor::countdown;
    case Role::button:
      return RoleColor::accent;
    default:
      return RoleColor::label;
  }
}

constexpr int32_t kIconPx = 24;  // an icon beside a 20 px role
constexpr int32_t kWeatherTwoLineShiftPx = 5;  // the two-line weather card's top inset to its bottom (Inset)
// The warning's "!", drawn (a bar and a dot) inside the triangle glyph's ink, which fills x 3..20 and y 4..18 of the
// 24 px icon box (Material's change_history, filled, weight 500; measured in the shots): the bar 2 px wide on the
// triangle's middle, y 8..13, the dot 2 x 2 at y 15..16, 2 px above the base (owner 2026-12-13: the footnote "!" was
// 12 px tall in the 15 px triangle and its dot poked out under the base).
constexpr int32_t kWarningMarkX = 11;
constexpr int32_t kWarningMarkWidth = 2;
constexpr int32_t kWarningBarTop = 8;
constexpr int32_t kWarningBarHeight = 6;
constexpr int32_t kWarningDotTop = 15;
constexpr int32_t kMetroMarkPx = kIconPx - 2 * kSpace2;  // the T mark at a glyph's ink (Material: 20 of 24 px)
constexpr int32_t kValueBlockPx = 26 + 50 + 26;
constexpr int32_t kCompactBlockPx = 22 + 34 + 22;

std::unordered_map<const lv_obj_t*, tags::Tag>& get_registry() {
  static std::unordered_map<const lv_obj_t*, tags::Tag> registry;
  return registry;
}

int32_t get_font_height(Role role) { return lv_font_get_line_height(get_style(role).font); }

// The padding that centres the font's own line in the role's line box.
int32_t get_pad_top(Role role) { return std::max<int32_t>(0, (line_box(role) - get_font_height(role)) / 2); }

void apply_role(lv_obj_t* label, Role role, Tone tone) {
  const RoleStyle style = get_style(role);
  const int32_t font_height = lv_font_get_line_height(style.font);
  const int32_t leading = std::max<int32_t>(0, style.line_box - font_height);
  lv_obj_set_style_text_font(label, style.font, 0);
  lv_obj_set_style_text_letter_space(label, style.letter_space, 0);
  lv_obj_set_style_text_line_space(label, leading, 0);
  lv_obj_set_style_pad_top(label, get_pad_top(role), 0);
  lv_obj_set_style_pad_bottom(label, leading - get_pad_top(role), 0);
  lv_obj_set_style_text_color(label, text_color(role, tone), 0);
  // The ring's value text may be two lines ("21h" / "32min"), each centred. Every other role sets no alignment of its
  // own, so a text takes its parent's: a widget that centres its label box (a tab, a segment, a button) centres its
  // lines (owner 2026-12-09: the tab bar's and the segmented control's labels showed left-aligned, as a role set
  // LV_TEXT_ALIGN_AUTO on every label since d32d125). Removed, not set to AUTO: a label's role can change in place.
  if (role == Role::ring_text || role == Role::ring_state || role == Role::ring_word) {
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  } else {
    lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_ALIGN, 0);
  }
  tags::Tag& tag = tags::tag(label, tags::Kind::text);
  tag.role = role;
}

lv_obj_t* make_label(lv_obj_t* parent, Role role, std::string_view text, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text(label, std::string(text).c_str());
  apply_role(label, role, tone);
  return label;
}

// The widest value or word a block of the form can show, in every language: the slot is fixed, so a card keeps its
// shape whatever the number.
// A value text in the value's place ("Gå nu", A7) is in text_role; a long countdown's ("2h 15min") fits the full slot
// (the compact form shows the leave time instead).
int32_t get_slot_width(Role value_role, Role word_role, Role text_role) {
  int32_t width = 0;
  for (std::string_view value : {"00:00", "−59", "120"}) width = std::max(width, text_width(value_role, value));
  for (copy::Language language : copy::kLanguages) {
    for (copy::CopyId id : {copy::CopyId::leave_now, copy::CopyId::departs_now}) {
      width = std::max(width, text_width(text_role, copy::get_copy(id, language)));
    }
    const copy::SplitCopy leave_in = copy::split_copy(copy::CopyId::leave_in, language);
    const copy::SplitCopy departs_in = copy::split_copy(copy::CopyId::departs_in, language);
    const std::string leave_at = copy::get_words(copy::CopyId::leave_at, language);
    for (std::string_view word : {leave_in.before, leave_in.after, copy::get_copy(copy::CopyId::leave_now, language),
                                  departs_in.before, departs_in.after, copy::get_copy(copy::CopyId::departs_now, language),
                                  std::string_view(leave_at), copy::get_copy(copy::CopyId::cancelled, language),
                                  copy::get_copy(copy::CopyId::minutes_unit, language)}) {
      width = std::max(width, text_width(word_role, word));
    }
  }
  return width;
}

int32_t get_value_slot_width() { return get_slot_width(Role::big_value, Role::countdown_word, Role::heading); }
int32_t get_compact_slot_width() { return get_slot_width(Role::compact_value, Role::caption, Role::compact_value); }

// A box of fixed height holding one text, centred both ways (the value box, the word and unit boxes).
lv_obj_t* make_cell(lv_obj_t* parent, int32_t height) {
  lv_obj_t* cell = internal::make_box(parent);
  lv_obj_set_size(cell, LV_PCT(100), height);
  lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(cell, tags::Kind::widget);
  return cell;
}

void add_cell_text(lv_obj_t* cell, Role role, const std::string& text, Tone tone) {
  if (!text.empty()) make_label(cell, role, text, tone);
}

// The role of a block's value in form: digits in the form's value role, a word or a value text in theirs.
Role get_value_role(const ValueBlock& block, BlockForm form) {
  switch (form) {
    case BlockForm::full:
      return block.is_value_word ? Role::countdown_word : block.is_value_text ? Role::heading : Role::big_value;
    case BlockForm::compact:
      return block.is_value_word ? Role::caption : Role::compact_value;
    case BlockForm::ring:
      return block.is_value_word ? Role::countdown_word : block.is_value_text ? Role::ring_text : Role::big_countdown_value;
  }
  return Role::big_value;
}

lv_obj_t* make_full_block(lv_obj_t* parent, const ValueBlock& block) {
  lv_obj_t* column = internal::make_box(parent);
  lv_obj_set_size(column, size(Size::value_slot), kValueBlockPx);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  tags::tag(column, tags::Kind::widget);
  add_cell_text(make_cell(column, line_box(Role::countdown_word)), Role::countdown_word, block.word, block.word_tone);
  lv_obj_t* value = make_cell(column, line_box(Role::big_value));
  tags::tag(value, tags::Kind::value_box);
  add_cell_text(value, get_value_role(block, BlockForm::full), block.value, block.value_tone);
  add_cell_text(make_cell(column, line_box(Role::countdown_word)), Role::countdown_word, block.unit, block.unit_tone);
  return column;
}

// The ring's change line: the words, centred (no icon: owner 2026-12-10, the timetable icon "serves no purpose").
void fill_change_cell(lv_obj_t* cell, const ValueBlock& block) {
  lv_obj_t* line_obj = line(cell, Gap::icon_text);
  add_cell_text(line_obj, Role::quiet, block.change, block.change_tone);
}

void update_change_cell(lv_obj_t* cell, const ValueBlock& block) {
  lv_obj_t* line_obj = lv_obj_get_child(cell, 0);
  const uint32_t count = lv_obj_get_child_count(line_obj);
  lv_obj_t* last = count > 0 ? lv_obj_get_child(line_obj, static_cast<int32_t>(count) - 1) : nullptr;
  const tags::Tag* tag = last != nullptr ? tags::get_tag(last) : nullptr;
  lv_obj_t* label = tag != nullptr && tag->kind == tags::Kind::text ? last : nullptr;
  if (block.change.empty()) {
    if (label != nullptr) lv_obj_delete(label);
  } else if (label == nullptr) {
    make_label(line_obj, Role::quiet, block.change, block.change_tone);
  } else {
    update_text(label, block.change, block.change_tone);
  }
}

// The ring's block: the change line under the unit is balanced by an empty box above the word, so the value sits on
// the ring's middle. The value box grows past the digits' 108 for a two-line value text ("21h" / "32min").
lv_obj_t* make_ring_block(lv_obj_t* parent, const ValueBlock& block, BlockForm form) {
  const Role value_role = Role::big_countdown_value;
  lv_obj_t* column = internal::make_box(parent);
  lv_obj_set_width(column, LV_PCT(100));
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  tags::tag(column, tags::Kind::widget);
  make_cell(column, line_box(Role::quiet));
  add_cell_text(make_cell(column, line_box(Role::countdown_word)), Role::countdown_word, block.word, block.word_tone);
  lv_obj_t* value = make_cell(column, line_box(value_role));
  lv_obj_set_height(value, LV_SIZE_CONTENT);
  lv_obj_set_style_min_height(value, line_box(value_role), 0);
  tags::tag(value, tags::Kind::value_box);
  add_cell_text(value, get_value_role(block, form), block.value, block.value_tone);
  add_cell_text(make_cell(column, line_box(Role::countdown_word)), Role::countdown_word, block.unit, block.unit_tone);
  fill_change_cell(make_cell(column, line_box(Role::quiet)), block);
  return column;
}

// The compact row's block (spec "Compact row"): the full block's arrangement, smaller: the word (caption 22) above the
// value box (compact_value 34), the unit (caption 22) under it, compact_slot wide; a value word ("Inställd") in
// caption in the value box.
lv_obj_t* make_compact_block(lv_obj_t* parent, const ValueBlock& block) {
  lv_obj_t* column = internal::make_box(parent);
  lv_obj_set_size(column, size(Size::compact_slot), kCompactBlockPx);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  tags::tag(column, tags::Kind::widget);
  add_cell_text(make_cell(column, line_box(Role::caption)), Role::caption, block.word, block.word_tone);
  lv_obj_t* value = make_cell(column, line_box(Role::compact_value));
  tags::tag(value, tags::Kind::value_box);
  add_cell_text(value, get_value_role(block, BlockForm::compact), block.value, block.value_tone);
  add_cell_text(make_cell(column, line_box(Role::caption)), Role::caption, block.unit, block.unit_tone);
  return column;
}

// The left column (the rest of the width) and the value slot, Gap::columns apart.
lv_obj_t* make_value_grid(lv_obj_t* parent, BlockForm form) {
  static const std::array<int32_t, 3> kColumns{LV_GRID_FR(1), get_value_slot_width(), LV_GRID_TEMPLATE_LAST};
  static const std::array<int32_t, 3> kCompactColumns{LV_GRID_FR(1), get_compact_slot_width(), LV_GRID_TEMPLATE_LAST};
  static constexpr std::array<int32_t, 2> kRows{LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
  lv_obj_set_layout(parent, LV_LAYOUT_GRID);
  lv_obj_set_grid_dsc_array(parent, (form == BlockForm::compact ? kCompactColumns : kColumns).data(), kRows.data());
  lv_obj_set_style_pad_column(parent, gap(Gap::columns), 0);
  return parent;
}

}  // namespace

namespace tags {

const Tag* get_tag(const lv_obj_t* obj) {
  const auto& registry = get_registry();
  const auto found = registry.find(obj);
  return found == registry.end() ? nullptr : &found->second;
}

Tag& tag(lv_obj_t* obj, Kind kind) {
  auto& registry = get_registry();
  const auto [entry, is_new] = registry.try_emplace(obj);
  if (is_new) {
    lv_obj_add_event_cb(
        obj, [](lv_event_t* e) { get_registry().erase(static_cast<lv_obj_t*>(lv_event_get_current_target(e))); },
        LV_EVENT_DELETE, nullptr);
  }
  entry->second.kind = kind;
  return entry->second;
}

}  // namespace tags

int32_t gap(Gap gap) {
  switch (gap) {
    case Gap::paragraph:
      return 0;
    case Gap::tight:
      return kSpace4;
    case Gap::in_line:
    case Gap::icon_text:
    case Gap::in_group:
    case Gap::under_bar:
      return kSpace8;
    case Gap::columns:
    case Gap::between_cards:
      return kSpace16;
    case Gap::between_groups:
      return kSpace24;
    case Gap::between_sections:
      return kSpace32;
  }
  return kSpace8;
}

int32_t inset(Inset inset) {
  switch (inset) {
    case Inset::screen:
    case Inset::commute_card_ver: return kSpace16;
    case Inset::weather_card_ver:
      return (size(Size::weather_row) - size(Size::icon_large)) / 2;
    // The second line's ink ends nearer its box's bottom than the icon line's starts from its top (measured in the
    // weather.umbrella and weather.warning_* shots, owner 2026-12-13: 20 px above, 10 below at 9 and 9): the card
    // keeps its 92 px and moves 5 px from the top to the bottom, 15 and 15.
    case Inset::weather_card_top_2:
      return (size(Size::weather_row) - size(Size::icon_large)) / 2 - kWeatherTwoLineShiftPx;
    case Inset::weather_card_bottom_2:
      return (size(Size::weather_row) - size(Size::icon_large)) / 2 + kWeatherTwoLineShiftPx;
    case Inset::card: break;
  }
  return kSpace16 + kSpace4;
}

int32_t size(Size size) {
  switch (size) {
    case Size::row:
    case Size::bar:
      return kRowHeight;
    case Size::row_two_line:
      return kBilingualRowHeight;
    case Size::status_bar:
      return kSpace32 + kSpace8;
    case Size::touch:
      return kMinTouchPx;
    case Size::value_slot:
      return get_value_slot_width();
    case Size::compact_slot:
      return get_compact_slot_width();
    case Size::time_bar:
    case Size::accent_bar:
      return kSpace4;
    case Size::ring:
      return 320;
    case Size::ring_stroke:
      return kSpace12;
    case Size::radius:
      return kRadius;
    case Size::event_art:
      return kSpace64 + kSpace48;  // 112 (owner 2026-12-13: about 30 % smaller than 160)
    case Size::icon:
      return kIconPx;
    case Size::icon_large:
      return kSpace48;
    case Size::weather_row:
      return kSpace64 + kSpace2;  // 66: Inset::card around a body line, the first weather row's height (owner)
    case Size::fade:
      return kSpace24;
    case Size::logo:
      return kSpace64 + kSpace48;
    case Size::loading_bar:
      return 2 * kSpace64 + kSpace32;
    case Size::line_chip_radius:
    case Size::line_chip_icon_gap:
    case Size::ring_word_lean:
      return kSpace4;
    case Size::route_chevron_gap:
    case Size::timeline_time_gap:
      return kSpace8;
  }
  return 0;
}

int32_t line_box(Role role) { return get_style(role).line_box; }

int32_t text_width(Role role, std::string_view text) {
  const RoleStyle style = get_style(role);
  return lv_text_get_width(text.data(), static_cast<uint32_t>(text.size()), style.font, style.letter_space);
}

std::string wrap_name_parts(Role role, std::string_view text, int32_t width_px) {
  std::string wrapped(text);
  if (text_width(role, text) <= width_px) return wrapped;
  if (const size_t at = wrapped.find(" ("); at != std::string::npos) wrapped[at] = '\n';
  // " · " breaks before the dot, which starts the next part's line tied to it by a no-break space: a "·" never ends a
  // line (UX review L1).
  constexpr std::string_view kJoiner = " \u00b7 ";      // " · "
  constexpr std::string_view kBroken = "\n\u00b7\u00a0";  // line break, "·", no-break space
  for (size_t at = wrapped.find(kJoiner); at != std::string::npos; at = wrapped.find(kJoiner, at + kBroken.size())) {
    wrapped.replace(at, kJoiner.size(), kBroken);
  }
  return wrapped;
}

int32_t count_lines(Role role, std::string_view text, int32_t width_px) {
  const RoleStyle style = get_style(role);
  const std::string owned(text);
  const int32_t font_height = lv_font_get_line_height(style.font);
  const int32_t line_space = std::max<int32_t>(0, style.line_box - font_height);
  lv_point_t text_size;
  lv_text_get_size(&text_size, owned.c_str(), style.font, style.letter_space, line_space, width_px, LV_TEXT_FLAG_NONE);
  return (text_size.y + line_space) / style.line_box;
}

std::string fit_lines(Role role, std::string_view text, int32_t width_px, int32_t max_lines) {
  if (count_lines(role, text, width_px) <= max_lines) return std::string(text);
  const auto with_ellipsis = [text](size_t length) { return trim_cut_end(text.substr(0, length)) + "\u2026"; };
  // The longest prefix (on a UTF-8 character boundary) that fits with the ellipsis.
  const auto is_boundary = [text](size_t index) {
    return index >= text.size() || (static_cast<unsigned char>(text[index]) & 0xC0) != 0x80;
  };
  size_t low = 0;
  size_t high = text.size();
  while (low < high) {
    size_t middle = (low + high + 1) / 2;
    while (middle > low && !is_boundary(middle)) --middle;
    if (middle == low) break;
    if (count_lines(role, with_ellipsis(middle), width_px) <= max_lines) {
      low = middle;
    } else {
      high = middle - 1;
      while (high > low && !is_boundary(high)) --high;
    }
  }
  // At the last word break when it costs less than a third of the prefix.
  const size_t space = text.substr(0, low).rfind(' ');
  if (space != std::string_view::npos && space > low - low / 3) low = space;
  return with_ellipsis(low);
}

lv_color_t text_color(Role role, Tone tone) {
  switch (tone) {
    case Tone::normal:
      switch (get_role_color(role)) {
        case RoleColor::label:
          return kColorLabel;
        case RoleColor::secondary:
          return kColorSecondaryLabel;
        case RoleColor::countdown:
          return kColorCountdown;
        case RoleColor::accent:
          return kColorAccent;
      }
      return kColorLabel;
    case Tone::quiet:
      return kColorSecondaryLabel;
    case Tone::label:
      return kColorLabel;
    case Tone::old_data:
      return kColorOldData;
    case Tone::past_leave_time:
      return kColorPastLeaveTime;
    case Tone::accent:
      return kColorAccent;
    case Tone::on_fill:
      return kColorOnFill;
    case Tone::destructive:
      return kColorRed;
    case Tone::positive:
      return kColorGreen;
    case Tone::delayed:
      return kColorRed;
    case Tone::warning:
      return kColorWarningFill;  // a fixed yellow in both appearances
    case Tone::warning_orange:
      return kColorOrange;  // systemOrange in each appearance: the bright warning colour
    case Tone::warning_red:
      return kColorRed;
    case Tone::warning_orange_text:
      return kColorWarningOrangeText;
    case Tone::warning_red_text:
      return kColorWarningRedText;
  }
  return kColorLabel;
}

lv_obj_t* text(lv_obj_t* parent, Role role, std::string_view text, Tone tone) {
  return make_label(parent, role, text, tone);
}

lv_obj_t* paragraph(lv_obj_t* parent, Role role, std::string_view text, Tone tone) {
  lv_obj_t* label = make_label(parent, role, text, tone);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(label, LV_PCT(100));
  return label;
}

namespace {

// The one cut (UX review 2026-12-09, Task 39 review I3; ui_kit/text_fit.h): text fitted to width_px as label draws it,
// in its own font and letter space.
std::string fit_to_label(lv_obj_t* label, std::string_view text, int32_t width_px) {
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const int32_t letter_space = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
  return fit_one_line(text, width_px, [font, letter_space](std::string_view line) {
    return lv_text_get_width(line.data(), static_cast<uint32_t>(line.size()), font, letter_space);
  });
}

// A cut label's whole text, kept as its size-changed callback's user data; the label shows it fitted.
void on_cut_size_changed(lv_event_t* e) {
  auto* label = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  const auto* whole = static_cast<const std::string*>(lv_event_get_user_data(e));
  const int32_t width = lv_obj_get_content_width(label);
  if (width <= 0) return;  // not laid out yet (a flex-grown label's first width): fitted once it has one
  const std::string fitted = fit_to_label(label, *whole, width);
  if (std::string_view(lv_label_get_text(label)) != fitted) lv_label_set_text(label, fitted.c_str());
}

void on_cut_deleted(lv_event_t* e) { delete static_cast<std::string*>(lv_event_get_user_data(e)); }

}  // namespace

std::string* internal::get_cut_text(lv_obj_t* label) {
  for (uint32_t index = 0; index < lv_obj_get_event_count(label); ++index) {
    lv_event_dsc_t* dsc = lv_obj_get_event_dsc(label, index);
    if (lv_event_dsc_get_cb(dsc) == on_cut_size_changed) {
      return static_cast<std::string*>(lv_event_dsc_get_user_data(dsc));
    }
  }
  return nullptr;
}

void internal::set_cut_text(lv_obj_t* label, std::string* whole, std::string_view text) {
  if (*whole != text) whole->assign(text);
  // Fitted to the label's width once it has one; before its first layout the size-changed event fits it.
  const int32_t width = lv_obj_get_content_width(label);
  const std::string fitted = width > 0 ? fit_to_label(label, text, width) : to_one_line(text);
  if (std::string_view(lv_label_get_text(label)) != fitted) lv_label_set_text(label, fitted.c_str());
}

void internal::attach_cut(lv_obj_t* label) {
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  auto* whole = new std::string(lv_label_get_text(label));
  const std::string line = to_one_line(*whole);  // fitted on its first layout
  if (line != *whole) lv_label_set_text(label, line.c_str());
  lv_obj_add_event_cb(label, on_cut_size_changed, LV_EVENT_SIZE_CHANGED, whole);
  lv_obj_add_event_cb(label, on_cut_deleted, LV_EVENT_DELETE, whole);
}

void internal::remove_cut(lv_obj_t* label) {
  std::string* whole = get_cut_text(label);
  if (whole == nullptr) return;
  lv_obj_remove_event_cb_with_user_data(label, on_cut_size_changed, whole);
  lv_obj_remove_event_cb_with_user_data(label, on_cut_deleted, whole);
  lv_label_set_text(label, to_one_line(*whole).c_str());
  delete whole;
}

bool is_cut(lv_obj_t* label) {
  const std::string* whole = internal::get_cut_text(label);
  return whole != nullptr && std::string_view(lv_label_get_text(label)) != to_one_line(*whole);
}

lv_obj_t* text_cut(lv_obj_t* parent, Role role, std::string_view text, Tone tone) {
  lv_obj_t* label = make_label(parent, role, text, tone);
  internal::attach_cut(label);
  lv_obj_set_size(label, LV_PCT(100), line_box(role));
  lv_obj_add_flag(label, kSlTextFlag);
  return label;
}

void set_text(lv_obj_t* label, std::string_view text) {
  if (std::string* whole = internal::get_cut_text(label)) {
    internal::set_cut_text(label, whole, text);
    return;
  }
  lv_label_set_text(label, std::string(text).c_str());
}

void set_tone(lv_obj_t* label, Tone tone) {
  const tags::Tag* tag = tags::get_tag(label);
  lv_obj_set_style_text_color(label, text_color(tag != nullptr ? tag->role : Role::body, tone), 0);
}

lv_obj_t* empty_line(lv_obj_t* parent, Role role) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_height(box, line_box(role));
  tags::tag(box, tags::Kind::widget);
  return box;
}

void keep_room(lv_obj_t* obj) {
  const tags::Tag* existing = tags::get_tag(obj);
  tags::tag(obj, existing != nullptr ? existing->kind : tags::Kind::widget).is_whole = true;
}

namespace {

// kIconMetro: the T mark (the line chips' make_t_mark) in the icon's box, at a glyph's ink. Its box is the label's text
// colour and its letter the colour behind the icon, both read again at each draw, so a chip turned on (white icons on
// the accent) or a held row keeps it right.
void add_metro_mark(lv_obj_t* label) {
  lv_label_set_text_static(label, "");
  lv_obj_t* box = internal::make_box(label);
  lv_obj_set_size(box, kMetroMarkPx, kMetroMarkPx);
  lv_obj_align(box, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_radius(box, size(Size::line_chip_radius), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(box, lv_obj_get_style_text_color(label, LV_PART_MAIN), 0);
  lv_obj_add_flag(box, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
  internal::on_event(box, LV_EVENT_DRAW_TASK_ADDED, [label](lv_event_t* e) {
    lv_draw_fill_dsc_t* fill = lv_draw_task_get_fill_dsc(lv_event_get_draw_task(e));
    if (fill != nullptr) fill->color = lv_obj_get_style_text_color(label, LV_PART_MAIN);
  });
  lv_obj_t* letter = lv_label_create(box);
  lv_label_set_text_static(letter, "T");
  lv_obj_set_style_text_font(letter, &font_headline, 0);
  lv_obj_align(letter, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_text_color(letter, internal::get_backdrop_color(lv_obj_get_parent(label)), 0);
  lv_obj_add_flag(letter, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
  internal::on_event(letter, LV_EVENT_DRAW_TASK_ADDED, [label](lv_event_t* e) {
    lv_draw_label_dsc_t* text = lv_draw_task_get_label_dsc(lv_event_get_draw_task(e));
    if (text != nullptr) text->color = internal::get_backdrop_color(lv_obj_get_parent(label));
  });
}

}  // namespace

lv_obj_t* icon(lv_obj_t* parent, const char* glyph, Role beside, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text_static(label, glyph);
  lv_obj_set_style_text_font(label, &font_icon, 0);
  lv_obj_set_style_text_color(label, text_color(beside, tone), 0);
  lv_obj_set_size(label, kIconPx, kIconPx);
  tags::Tag& tag = tags::tag(label, tags::Kind::icon);
  tag.icon_px = kIconPx;
  tag.role = beside;
  if (is_metro_icon(glyph)) add_metro_mark(label);
  if (std::string_view(glyph) == std::string_view(kIconWarning)) {
    // The warning: the yellow triangle with a dark "!" on it, readable on light and dark (owner 2026-12-07), the "!"
    // well inside the triangle.
    const auto add_part = [label](int32_t top, int32_t height) {
      lv_obj_t* part = lv_obj_create(label);
      lv_obj_remove_style_all(part);
      lv_obj_remove_flag(part, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
      lv_obj_set_style_bg_color(part, kColorOnWarning, 0);
      lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(part, kWarningMarkWidth / 2, 0);
      lv_obj_set_size(part, kWarningMarkWidth, height);
      lv_obj_set_pos(part, kWarningMarkX, top);
    };
    add_part(kWarningBarTop, kWarningBarHeight);
    add_part(kWarningDotTop, kWarningMarkWidth);
  }
  return label;
}

lv_obj_t* icon_large(lv_obj_t* parent, const char* glyph, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text_static(label, glyph);
  lv_obj_set_style_text_font(label, &font_icon_large, 0);
  lv_obj_set_style_text_color(label, text_color(Role::quiet, tone), 0);
  lv_obj_set_size(label, size(Size::icon_large), size(Size::icon_large));
  tags::Tag& tag = tags::tag(label, tags::Kind::icon);
  tag.icon_px = size(Size::icon_large);
  return label;
}

lv_obj_t* stack(lv_obj_t* parent, Gap gap_role) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_width(box, LV_PCT(100));
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, gap(gap_role), 0);
  tags::Tag& tag = tags::tag(box, tags::Kind::container);
  tag.gap = gap_role;
  tag.is_column = true;
  return box;
}

lv_obj_t* line(lv_obj_t* parent, Gap gap_role) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(box, gap(gap_role), 0);
  tags::Tag& tag = tags::tag(box, tags::Kind::container);
  tag.gap = gap_role;
  tag.is_column = false;
  return box;
}

lv_obj_t* wrap(lv_obj_t* parent, Gap gap_role) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_width(box, LV_PCT(100));
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(box, gap(gap_role), 0);
  lv_obj_set_style_pad_row(box, gap(gap_role), 0);
  tags::Tag& tag = tags::tag(box, tags::Kind::container);
  tag.gap = gap_role;
  tag.is_column = false;
  return box;
}

void set_gap_below_text(lv_obj_t* obj, Role text_role, Gap gap_role) {
  set_gap_before(obj, gap_role);
  // apply_role's label: its font's line centred in the role's line box; under the baseline the font's base_line and
  // the leading below it.
  const RoleStyle style = get_style(text_role);
  const int32_t leading = std::max<int32_t>(0, style.line_box - lv_font_get_line_height(style.font));
  const int32_t under_baseline = leading - get_pad_top(text_role) + style.font->base_line;
  lv_obj_set_style_margin_top(obj, lv_obj_get_style_margin_top(obj, LV_PART_MAIN) - under_baseline, 0);
}

void set_gap_before(lv_obj_t* obj, Gap gap_role) {
  const tags::Tag* parent_tag = tags::get_tag(lv_obj_get_parent(obj));
  const bool is_column = parent_tag == nullptr || parent_tag->is_column;
  const int32_t own = parent_tag != nullptr && parent_tag->gap ? gap(*parent_tag->gap) : 0;
  if (is_column) {
    lv_obj_set_style_margin_top(obj, gap(gap_role) - own, 0);
  } else {
    lv_obj_set_style_margin_left(obj, gap(gap_role) - own, 0);
  }
  const tags::Tag* existing = tags::get_tag(obj);
  tags::Tag& tag = tags::tag(obj, existing != nullptr ? existing->kind : tags::Kind::widget);
  tag.gap_before = gap_role;
}

void set_inset(lv_obj_t* obj, Inset inset_role) { lv_obj_set_style_pad_all(obj, inset(inset_role), 0); }

void set_inset_sides(lv_obj_t* obj, Inset inset_role) { lv_obj_set_style_pad_hor(obj, inset(inset_role), 0); }

void set_edges(lv_obj_t* obj, Gap top, Gap bottom) {
  lv_obj_set_style_pad_top(obj, gap(top), 0);
  lv_obj_set_style_pad_bottom(obj, gap(bottom), 0);
}

// How far a card's shadow reaches past the card: LVGL's own sum (lv_obj_calculate_ext_draw_size), half the blur plus
// one, plus the offset.
static void reach_card_shadow(lv_event_t* e) {
  lv_event_set_ext_draw_size(e, kCardShadowBlurPx / 2 + 1 + kCardShadowOfsYPx);
}

static bool has_shadow_reach(lv_obj_t* obj) {
  for (uint32_t i = 0; i < lv_obj_get_event_count(obj); ++i) {
    if (lv_event_dsc_get_cb(lv_obj_get_event_dsc(obj, i)) == reach_card_shadow) return true;
  }
  return false;
}

// LVGL 9.2 draws a child only inside its parent, or inside the parent's ext draw size with LV_OBJ_FLAG_OVERFLOW_VISIBLE
// (lv_obj_redraw). A stack as tall as its cards cut the last card's shadow off at its bottom edge (orchestrator
// 2026-12-13, the notice sheet). So the stacks that hug the card, up to the first box with a height of its own (a
// page's content, a scrolling list, the screen) or a card, let the shadow through; that box keeps clipping (nothing
// shows past it, under a tab bar), and its insets leave the shadow room.
static void let_shadow_through(lv_obj_t* box) {
  for (lv_obj_t* obj = lv_obj_get_parent(box); obj != nullptr; obj = lv_obj_get_parent(obj)) {
    const tags::Tag* tag = tags::get_tag(obj);
    const bool is_card = tag != nullptr && tag->kind == tags::Kind::card;
    const bool hugs_content = lv_obj_get_style_height(obj, LV_PART_MAIN) == LV_SIZE_CONTENT &&
                              lv_obj_get_style_flex_grow(obj, LV_PART_MAIN) == 0;  // a grown box has its own height
    if (is_card || !hugs_content || lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) || lv_obj_get_parent(obj) == nullptr) {
      break;
    }
    if (has_shadow_reach(obj)) continue;
    lv_obj_add_flag(obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(obj, reach_card_shadow, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj);
  }
}

void set_card_shadow(lv_obj_t* box) {
  if (kCardShadowOpa == LV_OPA_TRANSP) return;  // dark: no shadow at all (nothing for LVGL to draw)
  lv_obj_set_style_shadow_color(box, lv_color_black(), 0);
  lv_obj_set_style_shadow_opa(box, kCardShadowOpa, 0);
  lv_obj_set_style_shadow_width(box, kCardShadowBlurPx, 0);
  lv_obj_set_style_shadow_offset_y(box, kCardShadowOfsYPx, 0);
  let_shadow_through(box);
}

lv_obj_t* card(lv_obj_t* parent, CardKind kind) {
  lv_obj_t* box = internal::make_box(parent);
  lv_obj_set_width(box, LV_PCT(100));
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(box, inset(Inset::card), 0);
  if (kind == CardKind::commute) lv_obj_set_style_pad_ver(box, inset(Inset::commute_card_ver), 0);
  if (kind == CardKind::weather) lv_obj_set_style_pad_ver(box, inset(Inset::weather_card_ver), 0);
  if (kind == CardKind::weather_2) {
    lv_obj_set_style_pad_top(box, inset(Inset::weather_card_top_2), 0);
    lv_obj_set_style_pad_bottom(box, inset(Inset::weather_card_bottom_2), 0);
  }
  // The compact form's rows are tight + separator + tight apart, so three commutes and the notice fit (spec "Order and
  // fit"); every other card's items are in_group apart.
  Gap items = kind == CardKind::compact ? Gap::tight : Gap::in_group;
  if (kind == CardKind::weather || kind == CardKind::weather_2) items = Gap::paragraph;  // the lines read as one block (the icon's line has room)
  lv_obj_set_style_pad_row(box, gap(items), 0);
  lv_obj_set_style_bg_color(box, kColorGroupedBackground, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, kRadius, 0);
  lv_obj_set_style_clip_corner(box, true, 0);
  set_card_shadow(box);
  tags::Tag& tag = tags::tag(box, tags::Kind::card);
  tag.gap = items;
  tag.card_kind = kind;
  return box;
}

lv_obj_t* fade_bottom(lv_obj_t* scroller) {
  lv_obj_t* fade = internal::make_box(scroller);
  lv_obj_add_flag(fade, LV_OBJ_FLAG_FLOATING);  // not scrolled with the list, out of its layout
  lv_obj_remove_flag(fade, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(fade, LV_PCT(100), size(Size::fade));
  lv_obj_set_style_bg_color(fade, kColorBackground, 0);
  lv_obj_set_style_bg_opa(fade, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_grad_color(fade, kColorBackground, 0);
  lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_main_opa(fade, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_grad_opa(fade, LV_OPA_COVER, 0);
  tags::tag(fade, tags::Kind::widget);
  // At the list's bottom edge, shown only while more of the list lies below.
  const auto place = [](lv_event_t* e) {
    auto* mark = static_cast<lv_obj_t*>(lv_event_get_user_data(e));
    lv_obj_t* list = lv_obj_get_parent(mark);
    // To the list's visible bottom edge, its bottom padding included (rows scroll under it too).
    const int32_t y = lv_obj_get_content_height(list) + lv_obj_get_style_pad_bottom(list, LV_PART_MAIN) -
                      lv_obj_get_height(mark);
    if (lv_obj_get_y(mark) != y) lv_obj_set_y(mark, y);
    const bool is_more_below = lv_obj_get_scroll_bottom(list) > 0;
    if (lv_obj_has_flag(mark, LV_OBJ_FLAG_HIDDEN) == is_more_below) {
      if (is_more_below) {
        lv_obj_remove_flag(mark, LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_add_flag(mark, LV_OBJ_FLAG_HIDDEN);
      }
    }
  };
  lv_obj_add_event_cb(scroller, place, LV_EVENT_SCROLL, fade);
  lv_obj_add_event_cb(scroller, place, LV_EVENT_SIZE_CHANGED, fade);
  lv_obj_add_event_cb(scroller, place, LV_EVENT_LAYOUT_CHANGED, fade);
  lv_obj_add_flag(fade, LV_OBJ_FLAG_HIDDEN);
  return fade;
}

lv_obj_t* separator(lv_obj_t* parent) {
  lv_obj_t* line_obj = internal::make_box(parent);
  lv_obj_set_size(line_obj, LV_PCT(100), kSeparatorPx);
  lv_obj_set_style_bg_color(line_obj, kColorSeparator, 0);
  lv_obj_set_style_bg_opa(line_obj, LV_OPA_COVER, 0);
  tags::tag(line_obj, tags::Kind::widget);
  return line_obj;
}

lv_obj_t* value_block(lv_obj_t* parent, const ValueBlock& block, BlockForm form) {
  switch (form) {
    case BlockForm::full:
      return make_full_block(parent, block);
    case BlockForm::compact:
      return make_compact_block(parent, block);
    case BlockForm::ring:
      return make_ring_block(parent, block, BlockForm::ring);
  }
  return nullptr;
}

namespace {

// One cell of a block: its label (made, changed or removed), in role and tone; empty text: no label.
void update_cell(lv_obj_t* cell, Role role, const std::string& text, Tone tone) {
  lv_obj_t* label = lv_obj_get_child_count(cell) > 0 ? lv_obj_get_child(cell, 0) : nullptr;
  if (text.empty()) {
    if (label != nullptr) lv_obj_delete(label);
    return;
  }
  if (label == nullptr) {
    make_label(cell, role, text, tone);
    return;
  }
  const tags::Tag* tag = tags::get_tag(label);
  if (tag == nullptr || tag->role != role) {
    apply_role(label, role, tone);
    if (std::string_view(lv_label_get_text(label)) != text) lv_label_set_text(label, text.c_str());
    return;
  }
  update_text(label, text, tone);
}

}  // namespace

void update_value_block(lv_obj_t* block, const ValueBlock& value, BlockForm form) {
  const auto cell = [block](int32_t index) { return lv_obj_get_child(block, index); };
  switch (form) {
    case BlockForm::full:
      update_cell(cell(0), Role::countdown_word, value.word, value.word_tone);
      update_cell(cell(1), get_value_role(value, form), value.value, value.value_tone);
      update_cell(cell(2), Role::countdown_word, value.unit, value.unit_tone);
      return;
    case BlockForm::compact:
      update_cell(cell(0), Role::caption, value.word, value.word_tone);
      update_cell(cell(1), get_value_role(value, form), value.value, value.value_tone);
      update_cell(cell(2), Role::caption, value.unit, value.unit_tone);
      return;
    case BlockForm::ring:
      update_cell(cell(1), Role::countdown_word, value.word, value.word_tone);
      update_cell(cell(2), get_value_role(value, form), value.value, value.value_tone);
      update_cell(cell(3), Role::countdown_word, value.unit, value.unit_tone);
      update_change_cell(cell(4), value);
      return;
  }
}

namespace {

// The value card's grid in box: the left column and the slot (spec "Value block").
ValueCard fill_value_grid(lv_obj_t* box) {
  make_value_grid(box, BlockForm::full);
  lv_obj_t* left = stack(box, Gap::in_group);
  // The value block ends 8 px past the left column's last line (spec "Commute card"): the content is the left
  // column and that gap, at least the block's 102 px.
  lv_obj_set_style_pad_bottom(left, gap(Gap::in_group), 0);
  lv_obj_set_grid_cell(left, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_START, 0, 1);
  tags::tag(left, tags::Kind::container).is_lines = true;
  lv_obj_t* slot = internal::make_box(box);
  lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(slot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  // Centred on the row, not stretched: a stretched box keeps the row's first (taller) height on the next pass.
  lv_obj_set_grid_cell(slot, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
  tags::tag(slot, tags::Kind::widget);
  return {box, left, slot};
}

}  // namespace


ValueCard value_card(lv_obj_t* parent, CardKind kind) { return fill_value_grid(card(parent, kind)); }

ValueCard value_body(lv_obj_t* card_obj) {
  lv_obj_t* box = internal::make_box(card_obj);
  lv_obj_set_width(box, LV_PCT(100));
  tags::tag(box, tags::Kind::widget);
  const ValueCard body = fill_value_grid(box);
  // The day-off card's content is max(left column, 102) (spec "Day-off preview card"): what follows the body is
  // in_group under its last line.
  lv_obj_set_style_pad_bottom(body.left, 0, 0);
  return {card_obj, body.left, body.slot};
}

ValueCard hero_body(lv_obj_t* card_obj) {
  const ValueCard body = value_body(card_obj);
  lv_obj_t* box = lv_obj_get_parent(body.left);
  lv_obj_set_grid_cell(body.left, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
  tags::tag(box, tags::Kind::widget).is_whole = true;
  return body;
}

ValueCard compact_row(lv_obj_t* compact_card) {
  if (lv_obj_get_child_count(compact_card) > 0) separator(compact_card);
  lv_obj_t* row = internal::make_box(compact_card);
  lv_obj_set_width(row, LV_PCT(100));
  make_value_grid(row, BlockForm::compact);
  tags::Tag& row_tag = tags::tag(row, tags::Kind::widget);
  row_tag.layout_key = "commute_compact";
  // L1 and L2 a paragraph apart (0): L2 (26–52) then has its middle on the value box's (22–56), as the full card's L2
  // sits by its value.
  lv_obj_t* left = stack(row, Gap::paragraph);
  lv_obj_set_grid_cell(left, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_START, 0, 1);
  tags::tag(left, tags::Kind::container).is_lines = true;
  lv_obj_t* slot = internal::make_box(row);
  lv_obj_set_grid_cell(slot, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_START, 0, 1);
  tags::tag(slot, tags::Kind::widget);
  return {row, left, slot};
}

namespace {
lv_color_t get_mark_color(MarkKind kind) { return kind == MarkKind::replacement ? kColorOrange : kColorAccent; }
}  // namespace

lv_obj_t* accent_bar(lv_obj_t* block, MarkKind kind) {
  // A child of the block's card, out of its flow, in the card's inset beside the block.
  lv_obj_t* bar = internal::make_box(lv_obj_get_parent(block));
  lv_obj_add_flag(bar, LV_OBJ_FLAG_FLOATING);  // out of the card's flow (and of the layout check's insets)
  const int32_t width = size(Size::accent_bar);
  lv_obj_set_width(bar, width);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(bar, get_mark_color(kind), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  tags::tag(bar, tags::Kind::widget);
  // It follows the block's place and height (both known only once the card is laid out): on the block's size change,
  // and on the card's layout (LVGL 9.2 sends SIZE_CHANGED only for a new size, so a block that moves without resizing
  // is caught there).
  lv_obj_set_user_data(bar, block);
  const auto place = [](lv_event_t* e) {
    auto* mark = static_cast<lv_obj_t*>(lv_event_get_user_data(e));
    auto* target = static_cast<lv_obj_t*>(lv_obj_get_user_data(mark));
    const int32_t x = -(inset(Inset::card) + size(Size::accent_bar)) / 2;
    if (lv_obj_get_x(mark) != x || lv_obj_get_y(mark) != lv_obj_get_y(target)) lv_obj_set_pos(mark, x, lv_obj_get_y(target));
    if (lv_obj_get_height(mark) != lv_obj_get_height(target)) lv_obj_set_height(mark, lv_obj_get_height(target));
  };
  lv_obj_add_event_cb(block, place, LV_EVENT_SIZE_CHANGED, bar);
  lv_obj_add_event_cb(lv_obj_get_parent(block), place, LV_EVENT_LAYOUT_CHANGED, bar);
  return bar;
}

void update_accent_bar(lv_obj_t* bar, MarkKind kind) {
  const lv_color_t color = get_mark_color(kind);
  if (!lv_color_eq(lv_obj_get_style_bg_color(bar, LV_PART_MAIN), color)) lv_obj_set_style_bg_color(bar, color, 0);
}

int32_t get_top_in(lv_obj_t* obj, lv_obj_t* list) {
  settle_layout(lv_obj_get_screen(list));
  lv_area_t obj_area;
  lv_area_t list_area;
  lv_obj_get_coords(obj, &obj_area);
  lv_obj_get_coords(list, &list_area);
  return obj_area.y1 - list_area.y1;
}

void settle_layout(lv_obj_t* screen) {
  constexpr int32_t kPasses = 3;
  for (int32_t pass = 0; pass < kPasses; ++pass) {
    lv_obj_update_layout(screen);
    for (auto& [obj, tag] : get_registry()) {
      if (tag.kind == tags::Kind::container && !tag.is_column && lv_obj_get_screen(const_cast<lv_obj_t*>(obj)) == screen) {
        lv_obj_mark_layout_as_dirty(const_cast<lv_obj_t*>(obj));
      }
    }
  }
  lv_obj_update_layout(screen);
}

void set_layout_key(lv_obj_t* obj, std::string_view key) {
  const tags::Tag* existing = tags::get_tag(obj);
  tags::tag(obj, existing != nullptr ? existing->kind : tags::Kind::widget).layout_key = std::string(key);
}

}  // namespace ui_kit
