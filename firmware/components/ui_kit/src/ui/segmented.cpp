// make_segmented: iOS segmented control.
#include <memory>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {
constexpr int32_t kTrackInset = kSpace4;
constexpr int32_t kBilingualHeight = kSpace64;  // a segment with a second language line
}  // namespace

lv_obj_t* make_segmented(lv_obj_t* parent, std::span<const BilingualText> items, int32_t selected,
                         std::function<void(int32_t)> on_change, std::span<const char* const> icons) {
  bool is_bilingual = false;
  for (const BilingualText& item : items) is_bilingual = is_bilingual || !item.secondary.empty();

  lv_obj_t* track = internal::make_box(parent);
  lv_obj_set_size(track, LV_PCT(100), is_bilingual ? kBilingualHeight : size(Size::touch) + 2 * kTrackInset);
  tags::tag(track, tags::Kind::widget);
  lv_obj_set_style_bg_color(track, kColorPressed, 0);
  lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(track, kRadius, 0);
  lv_obj_set_style_pad_all(track, kTrackInset, 0);
  lv_obj_set_flex_flow(track, LV_FLEX_FLOW_ROW);

  auto shared_on_change = std::make_shared<std::function<void(int32_t)>>(std::move(on_change));
  for (size_t index = 0; index < items.size(); ++index) {
    lv_obj_t* segment = internal::make_box(track);
    lv_obj_set_height(segment, LV_PCT(100));
    lv_obj_set_flex_grow(segment, 1);
    lv_obj_set_style_radius(segment, kRadius - kTrackInset, 0);
    lv_obj_set_style_pad_hor(segment, kTrackInset, 0);
    lv_obj_set_flex_flow(segment, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(segment, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tags::tag(segment, tags::Kind::widget).is_centred = true;  // its words centred (owner 2026-12-09)
    lv_obj_set_style_bg_color(segment, kColorSelectedFill, LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(segment, LV_OPA_COVER, LV_STATE_CHECKED);
    if (static_cast<int32_t>(index) == selected) lv_obj_add_state(segment, LV_STATE_CHECKED);

    const char* icon = index < icons.size() ? icons[index] : nullptr;
    lv_obj_t* holder = segment;
    if (icon != nullptr) {
      // The icon and the words side by side, centred as one in the segment.
      holder = line(segment, Gap::icon_text);
      ui_kit::icon(holder, icon, Role::item);
    }
    lv_obj_t* label = make_bilingual_label(holder, items[index], Role::item);
    if (icon != nullptr) internal::fit_bilingual_to_text(label);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    internal::set_bilingual_colors(label, kColorLabel, kColorLabel, internal::kSecondaryOnColorOpa);

    internal::set_on_tap(segment, [segment, track, shared_on_change] {
      if (lv_obj_has_state(segment, LV_STATE_CHECKED)) return;
      for (uint32_t other = 0; other < lv_obj_get_child_count(track); ++other) {
        lv_obj_remove_state(lv_obj_get_child(track, static_cast<int32_t>(other)), LV_STATE_CHECKED);
      }
      lv_obj_add_state(segment, LV_STATE_CHECKED);
      if (*shared_on_change) (*shared_on_change)(lv_obj_get_index(segment));
    });
  }
  return track;
}

}  // namespace ui_kit
