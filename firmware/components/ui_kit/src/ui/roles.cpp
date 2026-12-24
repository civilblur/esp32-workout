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

enum class RoleColor { label, secondary, accent };

RoleStyle get_style(Role role) {
  switch (role) {
    case Role::title:
      return {&font_headline, 26, 0};
    case Role::heading:
      return {&font_title2, 34, 0};
    case Role::date_line:
    case Role::body:
    case Role::quiet:
    case Role::button:
      return {&font_body, 26, 0};
    case Role::caption:
      return {&font_footnote, 22, 0};
  }
  return {&font_body, 26, 0};
}

RoleColor get_role_color(Role role) {
  switch (role) {
    case Role::quiet:
    case Role::caption:
      return RoleColor::secondary;
    case Role::button:
      return RoleColor::accent;
    default:
      return RoleColor::label;
  }
}

constexpr int32_t kIconPx = 24;  // an icon beside a 20 px role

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
  lv_label_set_text(label, std::string(text).c_str());
  apply_role(label, role, tone);
  return label;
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
      return kSpace16;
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
      return kSpace32 + kSpace8;
    case Size::touch:
      return kMinTouchPx;
    case Size::radius:
      return kRadius;
    case Size::icon:
      return kIconPx;
    case Size::icon_large:
      return kSpace48;
  }
  return 0;
}

int32_t line_box(Role role) { return get_style(role).line_box; }

int32_t text_width(Role role, std::string_view text) {
  const RoleStyle style = get_style(role);
  return lv_text_get_width(text.data(), static_cast<uint32_t>(text.size()), style.font, style.letter_space);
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
          return kColorAccent;
      }
      return kColorLabel;
    case Tone::quiet:
      return kColorSecondaryLabel;
    case Tone::label:
      return kColorLabel;
    case Tone::accent:
      return kColorAccent;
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


lv_obj_t* icon(lv_obj_t* parent, const char* glyph, Role beside, Tone tone) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text_static(label, glyph);
  lv_obj_set_style_text_font(label, &font_icon, 0);
  lv_obj_set_style_text_color(label, text_color(beside, tone), 0);
  lv_obj_set_size(label, kIconPx, kIconPx);
  tags::Tag& tag = tags::tag(label, tags::Kind::icon);
  tag.icon_px = kIconPx;
  tag.role = beside;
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
    const bool hugs_content = lv_obj_get_style_height(obj, LV_PART_MAIN) == LV_SIZE_CONTENT &&
                              lv_obj_get_style_flex_grow(obj, LV_PART_MAIN) == 0;  // a grown box has its own height
    if (!hugs_content || lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) || lv_obj_get_parent(obj) == nullptr) {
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
