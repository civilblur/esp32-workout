// make_segmented: the segmented control.
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string_view>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {
constexpr int32_t kSegmentHeight = 42;
constexpr int32_t kSegmentTouchExtraPx = (kMinTouchPx - kSegmentHeight) / 2;
constexpr int32_t kSegmentMinWidth = 64;
constexpr int32_t kSegmentPadHor = kSpace12;

// The words of a segment (and its icon): accent_text when selected, secondary_label otherwise.
void set_segment_look(lv_obj_t* segment, bool is_selected, bool is_enabled = true) {
  const lv_color_t color = is_selected && is_enabled ? kColorAccentText : kColorSecondaryLabel;
  lv_obj_t* first = lv_obj_get_child(segment, 0);
  const tags::Tag* tag = tags::get_tag(first);
  if (tag != nullptr && !tag->is_column) {  // an icon line
    lv_obj_set_style_text_color(lv_obj_get_child(first, 0), color, 0);
    internal::set_bilingual_colors(lv_obj_get_child(first, 1), color, color);
  } else {
    internal::set_bilingual_colors(first, color, color);
  }
}

// Every label under obj without its role's letter tracking (set_segmented_figures); returns the first one.
lv_obj_t* set_untracked(lv_obj_t* obj) {
  lv_obj_t* first = nullptr;
  if (lv_obj_check_type(obj, &lv_label_class)) {
    lv_obj_set_style_text_letter_space(obj, 0, 0);
    first = obj;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    lv_obj_t* found = set_untracked(lv_obj_get_child(obj, static_cast<int32_t>(index)));
    if (first == nullptr) first = found;
  }
  return first;
}

// The code point of UTF-8 text starting at its byte at (a lead byte); 0 for none.
uint32_t decode_utf8_at(std::string_view text, size_t at) {
  if (at >= text.size()) return 0;
  const auto lead = static_cast<uint8_t>(text[at]);
  const size_t count = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
  uint32_t code = count == 1 ? lead : lead & (0x7F >> count);
  for (size_t index = 1; index < count && at + index < text.size(); ++index) {
    code = (code << 6) | (static_cast<uint8_t>(text[at + index]) & 0x3F);
  }
  return code;
}

// A figure segment's words centred by their ink (UX review 2026-12-28): a width of its own, as is_compact's (LVGL
// centres nothing in a content-sized box its min width stretched: 0° stood at the left), and the left padding grown by
// the last glyph's right bearing less the first glyph's left bearing.
void centre_figures_ink(lv_obj_t* segment, lv_obj_t* label) {
  const std::string_view text = lv_label_get_text(label);
  if (text.empty()) return;
  size_t last_at = text.size() - 1;
  while (last_at > 0 && (static_cast<uint8_t>(text[last_at]) & 0xC0) == 0x80) --last_at;
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  lv_font_glyph_dsc_t first{};
  lv_font_glyph_dsc_t last{};
  if (!lv_font_get_glyph_dsc(font, &first, decode_utf8_at(text, 0), 0) ||
      !lv_font_get_glyph_dsc(font, &last, decode_utf8_at(text, last_at), 0)) {
    return;
  }
  const int32_t left_bearing = first.ofs_x;
  const int32_t right_bearing = static_cast<int32_t>(last.adv_w) - last.ofs_x - static_cast<int32_t>(last.box_w);
  const int32_t pad_left = std::max<int32_t>(0, kSegmentPadHor + right_bearing - left_bearing);
  lv_obj_set_style_pad_left(segment, pad_left, 0);
  lv_obj_set_style_pad_right(segment, kSegmentPadHor, 0);
  const int32_t words = lv_text_get_width(text.data(), static_cast<uint32_t>(text.size()), font, 0);
  lv_obj_set_width(segment, std::max(kMinTouchPx, pad_left + words + kSegmentPadHor));
}
}  // namespace

lv_obj_t* make_segmented(lv_obj_t* parent, std::span<const BilingualText> items, int32_t selected,
                         std::function<void(int32_t)> on_change, std::span<const char* const> icons,
                         bool is_content_width, bool is_compact) {
  lv_obj_t* track = internal::make_box(parent);
  lv_obj_set_size(track, is_content_width ? LV_SIZE_CONTENT : LV_PCT(100), LV_SIZE_CONTENT);
  tags::tag(track, tags::Kind::widget);
  lv_obj_set_style_radius(track, kRadius, 0);
  lv_obj_set_style_border_width(track, kSeparatorPx, 0);  // a 1 px outline, no fill
  lv_obj_set_style_border_color(track, kColorSeparator, 0);
  lv_obj_set_style_pad_all(track, 0, 0);
  lv_obj_set_flex_flow(track, LV_FLEX_FLOW_ROW);
  // Content-width segments are touched over kMinTouchPx, beyond the track: LVGL looks for them there only when the
  // track overflows and draws that far (and only inside the track's parent: the session bar, 48 px).
  if (is_content_width) {
    lv_obj_add_flag(track, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    internal::on_event(track, LV_EVENT_REFR_EXT_DRAW_SIZE,
                       [](lv_event_t* e) { lv_event_set_ext_draw_size(e, kSegmentTouchExtraPx); });
    lv_obj_refresh_ext_draw_size(track);
  }

  auto shared_on_change = std::make_shared<std::function<void(int32_t)>>(std::move(on_change));
  for (size_t index = 0; index < items.size(); ++index) {
    lv_obj_t* segment = internal::make_box(track);
    lv_obj_set_height(segment, kSegmentHeight);
    if (is_content_width) {
      lv_obj_set_style_min_width(segment, kMinTouchPx, 0);
      lv_obj_set_ext_click_area(segment, kSegmentTouchExtraPx);
      // A width of its own: LVGL centres nothing in a content-sized box that its min width stretched.
      if (is_compact) {
        const int32_t words = text_width(Role::button, items[index].primary);
        lv_obj_set_width(segment, std::max(kMinTouchPx, words + 2 * kSpace8));
      }
    } else {
      lv_obj_set_flex_grow(segment, 1);
      lv_obj_set_style_min_width(segment, kSegmentMinWidth, 0);
    }
    lv_obj_set_style_radius(segment, kRadius, 0);
    lv_obj_set_style_pad_hor(segment, is_compact ? kSpace8 : kSegmentPadHor, 0);
    // An optical nudge: a tabular "1" (the variants' "B1") has its room at the right, so the words look left of the
    // middle in a segment this narrow.
    if (is_content_width && !is_compact) lv_obj_set_style_pad_left(segment, kSegmentPadHor + kSpace2, 0);
    lv_obj_set_flex_flow(segment, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(segment, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tags::tag(segment, tags::Kind::widget).is_centred = true;  // its words centred (owner 2026-12-09)
    lv_obj_set_style_bg_color(segment, kColorAccentFill, LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(segment, LV_OPA_COVER, LV_STATE_CHECKED);
    if (static_cast<int32_t>(index) == selected) lv_obj_add_state(segment, LV_STATE_CHECKED);

    const char* icon = index < icons.size() ? icons[index] : nullptr;
    lv_obj_t* holder = segment;
    if (icon != nullptr) {
      // The icon and the words side by side, centred as one in the segment.
      holder = line(segment, Gap::icon_text);
      ui_kit::icon(holder, icon, Role::button);
    }
    lv_obj_t* label = make_bilingual_label(holder, items[index], Role::button);
    if (icon != nullptr || is_content_width) internal::fit_bilingual_to_text(label);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    set_segment_look(segment, static_cast<int32_t>(index) == selected);

    internal::set_on_tap(segment, [segment, track, shared_on_change] {
      if (lv_obj_has_state(segment, LV_STATE_CHECKED)) return;
      for (uint32_t other = 0; other < lv_obj_get_child_count(track); ++other) {
        lv_obj_t* other_segment = lv_obj_get_child(track, static_cast<int32_t>(other));
        lv_obj_remove_state(other_segment, LV_STATE_CHECKED);
        set_segment_look(other_segment, false);
      }
      lv_obj_add_state(segment, LV_STATE_CHECKED);
      set_segment_look(segment, true);
      if (*shared_on_change) (*shared_on_change)(lv_obj_get_index(segment));
    });
  }
  return track;
}

void set_segmented_enabled(lv_obj_t* segmented, bool is_enabled) {
  lv_obj_set_style_border_color(segmented, is_enabled ? kColorSeparator : kColorOff, 0);
  for (uint32_t index = 0; index < lv_obj_get_child_count(segmented); ++index) {
    lv_obj_t* segment = lv_obj_get_child(segmented, static_cast<int32_t>(index));
    set_segment_look(segment, lv_obj_has_state(segment, LV_STATE_CHECKED), is_enabled);
    if (is_enabled) {
      lv_obj_add_flag(segment, LV_OBJ_FLAG_CLICKABLE);
    } else {
      lv_obj_remove_flag(segment, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_remove_state(segment, LV_STATE_PRESSED);
    }
  }
}

void set_segmented_figures(lv_obj_t* segmented) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(segmented); ++index) {
    lv_obj_t* segment = lv_obj_get_child(segmented, static_cast<int32_t>(index));
    lv_obj_t* label = set_untracked(segment);
    if (label != nullptr) centre_figures_ink(segment, label);
  }
}

}  // namespace ui_kit
