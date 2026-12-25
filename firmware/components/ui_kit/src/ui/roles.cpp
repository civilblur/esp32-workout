// The layout system's one role map (docs/superpowers/specs/2026-12-03-layout-system.md, sections 1, 2 and 4): every
// type role to its font, line box and colour, every spacing role to its pixels, and the containers built from them. The only place outside the token headers and ui_kit's widgets where a font or a pixel value is
// named (tools/check_roles.py).
#include "ui_kit/roles.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "ui_kit/fonts.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/text_case.h"
#include "ui_kit/text_fit.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// The SIBYL type scale (plan 3a, Global Constraints). The font's own line height is the role's line box
// (tools/fix_font_metrics.py), so a label needs no padding or leading.
struct RoleStyle {
  const lv_font_t* font;
  int32_t line_box;
  int32_t letter_space;
};

enum class RoleColor { label, secondary, accent };

RoleStyle get_style(Role role) {
  switch (role) {
    case Role::label:
      return {&font_label, 16, 2};
    case Role::body:
      return {&font_body, 22, 0};
    case Role::item:
      return {&font_item, 26, 0};
    case Role::button:
      return {&font_button, 20, 2};
    case Role::title:
      return {&font_title, 32, 1};
    case Role::readout:
      return {&font_readout, 44, 0};
    case Role::numeral:
      return {&font_numeral, 96, 0};
    case Role::tag:
      return {&font_tag, 16, 0};
  }
  return {&font_item, 26, 0};
}

RoleColor get_role_color(Role role) {
  switch (role) {
    case Role::label:
    case Role::tag:
      return RoleColor::secondary;
    case Role::button:
      return RoleColor::accent;
    default:
      return RoleColor::label;
  }
}

constexpr int32_t kIconPx = 24;  // an icon beside a role: its box
constexpr int32_t kControlPx = 44;       // the mockups' button grid
constexpr int32_t kSessionListPx = 184;  // SessionSet.dc.html
constexpr int32_t kMuscleNamePx = 104;   // Stats.dc.html
constexpr int32_t kMuscleValuePx = 40;   // "LAST" in the label role
constexpr int32_t kFigureCardPx = 38;
constexpr int32_t kFigureRoutinePx = 29;  // Routines.dc.html: its MuscleIcon of size 48
constexpr int32_t kFigureChoicePx = 22;  // RoutineEdit.dc.html: its MuscleIcon of size 36
constexpr int32_t kFigureTitlePx = 48;   // ExerciseEdit.dc.html: its MuscleIcon of size 80
constexpr int32_t kPicturePx = 232;      // DESIGN-LANGUAGE "Exercise pictures"
constexpr int32_t kCodeBoxPx = 52;       // Pairing.dc.html

std::unordered_map<const lv_obj_t*, tags::Tag>& get_registry() {
  static std::unordered_map<const lv_obj_t*, tags::Tag> registry;
  return registry;
}

void apply_role(lv_obj_t* label, Role role, Tone tone) {
  const RoleStyle style = get_style(role);
  lv_obj_set_style_text_font(label, style.font, 0);
  lv_obj_set_style_text_letter_space(label, style.letter_space, 0);
  lv_obj_set_style_text_line_space(label, 0, 0);
  lv_obj_set_style_pad_top(label, 0, 0);
  lv_obj_set_style_pad_bottom(label, 0, 0);
  lv_obj_set_style_text_color(label, text_color(role, tone), 0);
  // No role sets an alignment of its own, so a text takes its parent's: a widget that centres its label box (a tab, a
  // segment, a button) centres its lines (owner 2026-12-09: the tab bar's and the segmented control's labels showed
  // left-aligned, as a role set LV_TEXT_ALIGN_AUTO on every label since d32d125). Removed, not set to AUTO: a label's
  // role can change in place.
  lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_ALIGN, 0);
  tags::Tag& tag = tags::tag(label, tags::Kind::text);
  tag.role = role;
}

lv_obj_t* make_label(lv_obj_t* parent, Role role, std::string_view text, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text(label, internal::shown_text(role, text).c_str());
  apply_role(label, role, tone);
  return label;
}

}  // namespace

// The one choke point for upper-casing: every text a role shows or measures goes through here.
std::string internal::shown_text(Role role, std::string_view text) {
  switch (role) {
    case Role::label:
    case Role::button:
    case Role::title:
      return to_upper_latin1(text);
    case Role::body:
    case Role::item:
    case Role::readout:
    case Role::numeral:
    case Role::tag:
      break;
  }
  return std::string(text);
}

const lv_font_t* internal::get_role_font(Role role) { return get_style(role).font; }
int32_t internal::get_role_letter_space(Role role) { return get_style(role).letter_space; }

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
    case Gap::under_header:
      return kSpace12;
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
      return kMargin;
    case Inset::card:
      break;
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
      return kSpace32;
    case Size::touch:
      return kMinTouchPx;
    case Size::radius:
      return kRadius;
    case Size::icon:
      return kIconPx;
    case Size::control:
      return kControlPx;
    case Size::stepper_value:
      return kSpace64;
    case Size::stepper_value_wide:
      return kSpace64 + kSpace12;
    case Size::session_list:
      return kSessionListPx;
    case Size::session_bar:
    case Size::switch_row:
      return kSpace48;
    case Size::muscle_row:
      return kSpace24;
    case Size::muscle_name:
      return kMuscleNamePx;
    case Size::muscle_value:
      return kMuscleValuePx;
    case Size::layer_header:
    case Size::split_chevron:
    case Size::log_button:
      return kRowHeight;
    case Size::figure_card:
      return kFigureCardPx;
    case Size::figure_row:
      return kSpace24;
    case Size::figure_routine:
      return kFigureRoutinePx;
    case Size::figure_choice:
      return kFigureChoicePx;
    case Size::figure_title:
      return kFigureTitlePx;
    case Size::picture:
      return kPicturePx;
    case Size::note_field:
      return 86;
    case Size::code_box:
      return kCodeBoxPx;
  }
  return 0;
}

int32_t line_box(Role role) { return get_style(role).line_box; }

int32_t text_width(Role role, std::string_view text) {
  const RoleStyle style = get_style(role);
  const std::string shown = internal::shown_text(role, text);
  return lv_text_get_width(shown.data(), static_cast<uint32_t>(shown.size()), style.font, style.letter_space);
}

std::string fit_lines(Role role, std::string_view text, int32_t width_px, int32_t max_lines) {
  const RoleStyle style = get_style(role);
  const auto fits = [&](std::string_view candidate) {
    const std::string shown = internal::shown_text(role, candidate);
    lv_point_t box{};
    lv_text_get_size(&box, shown.c_str(), style.font, style.letter_space, 0, width_px, LV_TEXT_FLAG_NONE);
    return box.y <= max_lines * style.line_box;
  };
  if (fits(text)) return std::string(text);
  std::string start(text);
  while (!start.empty()) {
    // One UTF-8 character less.
    while (!start.empty() && (static_cast<unsigned char>(start.back()) & 0xC0) == 0x80) start.pop_back();
    if (!start.empty()) start.pop_back();
    while (!start.empty() && (start.back() == ' ' || start.back() == '\n')) start.pop_back();
    if (fits(start + "…")) break;
  }
  return start + "…";
}

lv_color_t text_color(Role role, Tone tone) {
  switch (tone) {
    case Tone::normal:
      switch (get_role_color(role)) {
        case RoleColor::label:
          return kColorLabel;
        case RoleColor::secondary:
          return kColorSecondaryLabel;
        case RoleColor::accent:
          return kColorAccentText;
      }
      return kColorLabel;
    case Tone::quiet:
      return kColorSecondaryLabel;
    case Tone::label:
      return kColorLabel;
    case Tone::accent:
      return kColorAccentText;
    case Tone::warn:
      return kColorWarn;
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

void internal::set_cut_text(lv_obj_t* label, std::string* whole, std::string_view given) {
  const tags::Tag* tag = tags::get_tag(label);
  const std::string text = shown_text(tag != nullptr ? tag->role : Role::item, given);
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
  const tags::Tag* tag = tags::get_tag(label);
  lv_label_set_text(label, internal::shown_text(tag != nullptr ? tag->role : Role::item, text).c_str());
}

void set_tone(lv_obj_t* label, Tone tone) {
  const tags::Tag* tag = tags::get_tag(label);
  lv_obj_set_style_text_color(label, text_color(tag != nullptr ? tag->role : Role::item, tone), 0);
}


lv_obj_t* icon(lv_obj_t* parent, const char* glyph, Role beside, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text_static(label, glyph);
  lv_obj_set_style_text_font(label, &font_icon, 0);
  lv_obj_set_style_text_color(label, text_color(beside, tone), 0);
  lv_obj_set_size(label, kIconPx, kIconPx);
  lv_obj_set_style_pad_top(label, (kIconPx - font_icon.line_height) / 2, 0);
  tags::Tag& tag = tags::tag(label, tags::Kind::icon);
  tag.icon_px = kIconPx;
  tag.role = beside;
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

void set_left_edge(lv_obj_t* obj, Gap left) { lv_obj_set_style_pad_left(obj, gap(left), 0); }

lv_obj_t* make_slot(lv_obj_t* parent) {
  lv_obj_t* slot = stack(parent, Gap::paragraph);
  lv_obj_set_height(slot, 0);
  lv_obj_set_flex_grow(slot, 1);
  tags::tag(slot, tags::Kind::container).is_whole = true;
  return slot;
}

lv_obj_t* separator(lv_obj_t* parent) {
  lv_obj_t* line_obj = internal::make_box(parent);
  lv_obj_set_size(line_obj, LV_PCT(100), kSeparatorPx);
  lv_obj_set_style_bg_color(line_obj, kColorSeparator, 0);
  lv_obj_set_style_bg_opa(line_obj, LV_OPA_COVER, 0);
  tags::tag(line_obj, tags::Kind::widget);
  return line_obj;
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
