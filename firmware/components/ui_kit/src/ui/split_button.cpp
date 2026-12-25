// make_split_button and open_menu (GLOSSARY "Split button"): the main action, and a menu of the rarer ones.
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kDividerInsetPx = 10;  // the divider from the top and the bottom
constexpr lv_opa_t kDividerOpa = LV_OPA_50;
constexpr int32_t kMenuGapPx = kSpace8;

struct Split {
  lv_obj_t* words = nullptr;
  lv_obj_t* divider = nullptr;
  lv_obj_t* chevron = nullptr;  // the icon
  bool is_enabled = true;

  // The words and the icon on the parts' grounds: background on a pressed (accent) one.
  lv_color_t get_color(bool is_pressed) const {
    if (!is_enabled) return kColorSecondaryLabel;
    return is_pressed ? kColorBackground : kColorAccentText;
  }
};

lv_obj_t* make_part(lv_obj_t* parent) {
  lv_obj_t* part = internal::make_box(parent);
  lv_obj_set_height(part, LV_PCT(100));
  lv_obj_set_style_bg_color(part, kColorAccent, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(part, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(part, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(part, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(part, tags::Kind::widget).is_centred = true;
  return part;
}

void set_enabled(lv_obj_t* split_button, Split& split, bool is_enabled) {
  split.is_enabled = is_enabled;
  lv_obj_set_style_border_color(split_button, is_enabled ? kColorAccent : kColorOff, 0);
  lv_obj_set_style_bg_opa(split_button, is_enabled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(split.divider, is_enabled ? kColorAccent : kColorOff, 0);
  for (lv_obj_t* part : {lv_obj_get_parent(split.words), lv_obj_get_parent(split.chevron)}) {
    if (is_enabled) {
      lv_obj_add_flag(part, LV_OBJ_FLAG_CLICKABLE);
    } else {
      lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_remove_state(part, LV_STATE_PRESSED);
    }
  }
  // A part held by a finger keeps its pressed colour.
  for (lv_obj_t* content : {split.words, split.chevron}) {
    const bool is_pressed = lv_obj_has_state(lv_obj_get_parent(content), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(content, split.get_color(is_pressed), 0);
  }
}

lv_obj_t* make_menu_row(lv_obj_t* menu, const MenuItem& item) {
  lv_obj_t* row = internal::make_box(menu);
  lv_obj_set_size(row, LV_PCT(100), size(Size::row));
  lv_obj_set_style_bg_color(row, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_pad_hor(row, kSpace16, 0);
  lv_obj_set_style_pad_column(row, kSpace12, 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(row, tags::Kind::widget);
  const Tone tone = item.is_enabled ? Tone::label : Tone::quiet;
  if (item.icon != nullptr) {
    lv_obj_t* glyph = icon(row, item.icon, Role::button, tone);
    // The glyph's line is shorter than its box: centre it, so it shares its centre with the words beside it.
    lv_obj_set_style_pad_top(glyph, (size(Size::icon) - font_icon.line_height) / 2, 0);
  }
  lv_obj_t* words = internal::make_line_label(row, item.text, Role::button, tone);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);
  if (!item.detail.empty()) text(row, Role::body, item.detail, Tone::quiet);
  return row;
}

// What an open menu knows of its anchor: a child put in it, of no size, that goes when the anchor goes. A callback on
// the anchor itself would be added, and later removed, while the anchor may be handling an event (a menu opened from
// its own tap), which LVGL 9.2.2 does not allow (lv_event_send holds on to the list).
struct MenuLink {
  lv_obj_t* watcher;  // nullptr once deleted
  lv_obj_t* cover;    // nullptr once deleted
};

lv_obj_t* make_watcher(lv_obj_t* anchor) {
  lv_obj_t* watcher = internal::make_box(anchor);
  lv_obj_add_flag(watcher, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN));
  lv_obj_set_size(watcher, 0, 0);
  tags::tag(watcher, tags::Kind::widget);
  return watcher;
}

}  // namespace

lv_obj_t* make_split_button(lv_obj_t* parent, std::string_view words, std::function<void()> on_main,
                            std::function<void()> on_menu) {
  auto split = std::make_shared<Split>();
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, LV_PCT(100), size(Size::log_button));
  lv_obj_set_style_border_width(button, kSeparatorPx, 0);
  lv_obj_set_style_bg_color(button, kColorAccentFill, 0);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(button, tags::Kind::widget);
  lv_obj_set_user_data(button, split.get());  // update_split_button's; the delete handler below owns it
  internal::on_event(button, LV_EVENT_DELETE, [split](lv_event_t*) {});

  lv_obj_t* main_part = make_part(button);
  lv_obj_set_width(main_part, 0);
  lv_obj_set_flex_grow(main_part, 1);
  split->words = text(main_part, Role::button, words);

  split->divider = internal::make_box(button);
  lv_obj_set_size(split->divider, kSeparatorPx, size(Size::log_button) - 2 * kDividerInsetPx);
  lv_obj_set_style_bg_opa(split->divider, kDividerOpa, 0);
  tags::tag(split->divider, tags::Kind::widget);

  lv_obj_t* menu_part = make_part(button);
  lv_obj_set_width(menu_part, size(Size::split_chevron));
  split->chevron = internal::make_medium_icon(menu_part, kIconExpandLess, kColorAccentText);

  internal::set_on_enabled_tap(main_part, std::move(on_main));
  internal::set_on_enabled_tap(menu_part, std::move(on_menu));
  // Shared: the button's reference goes before its parts do.
  internal::on_pressed_change(main_part, [split](bool is_pressed) {
    lv_obj_set_style_text_color(split->words, split->get_color(is_pressed), 0);
  });
  internal::on_pressed_change(menu_part, [split](bool is_pressed) {
    lv_obj_set_style_text_color(split->chevron, split->get_color(is_pressed), 0);
  });
  set_enabled(button, *split, true);
  return button;
}

void update_split_button(lv_obj_t* split_button, std::string_view words, bool is_enabled, bool is_menu_open) {
  auto& split = *static_cast<Split*>(lv_obj_get_user_data(split_button));
  set_text(split.words, words);
  lv_label_set_text_static(split.chevron, is_menu_open ? kIconExpandMore : kIconExpandLess);
  set_enabled(split_button, split, is_enabled);
}

void open_menu(lv_obj_t* anchor, std::span<const MenuItem> items, std::function<void()> on_closed,
               lv_obj_t* over) {
  lv_obj_t* screen = lv_obj_get_screen(anchor);
  lv_obj_update_layout(screen);
  lv_area_t at;
  lv_obj_get_coords(anchor, &at);
  // Over the whole screen, the anchor too: a tap anywhere but a row only closes the menu.
  lv_obj_t* cover = internal::make_cover(screen);
  auto closed = std::make_shared<std::function<void()>>(std::move(on_closed));
  // Copies before the calls: on_closed may delete the screen at once, and the handlers holding these with it.
  const auto close = [cover, closed] {
    internal::delete_later(cover);
    const std::function<void()> call = *closed;
    if (call) call();
  };
  internal::set_on_tap(cover, close);
  // An anchor deleted under its menu (a rebuilt screen, a row's tap) takes the menu with it. Either may be deleted
  // first: the watcher says when it goes, and the cover, going, only deletes a watcher that is still there.
  auto link = std::make_shared<MenuLink>(MenuLink{.watcher = make_watcher(anchor), .cover = cover});
  internal::on_event(link->watcher, LV_EVENT_DELETE, [link](lv_event_t*) {
    link->watcher = nullptr;
    if (link->cover != nullptr) internal::delete_later(link->cover);
  });
  internal::on_event(cover, LV_EVENT_DELETE, [link](lv_event_t*) {
    link->cover = nullptr;
    if (link->watcher != nullptr) lv_obj_delete(link->watcher);
  });

  lv_obj_t* menu = internal::make_box(cover);
  const auto height = static_cast<int32_t>(items.size()) * size(Size::row) + 2 * kSeparatorPx;
  const int32_t bottom = at.y1 - kMenuGapPx;
  int32_t top = bottom - height;
  if (over != nullptr && lv_obj_is_visible(over)) {
    lv_area_t under;
    lv_obj_get_coords(over, &under);
    if (under.y1 < top && under.y2 >= top) top = under.y1;  // no sliver of it above the menu
  }
  lv_obj_set_size(menu, lv_area_get_width(&at), bottom - top);
  lv_obj_set_pos(menu, at.x1, top);
  lv_obj_add_flag(menu, LV_OBJ_FLAG_CLICKABLE);  // its outline is not "outside"
  lv_obj_set_style_bg_color(menu, kColorBackground, 0);
  lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(menu, kSeparatorPx, 0);
  lv_obj_set_style_border_color(menu, kColorSeparator, 0);
  lv_obj_set_flex_flow(menu, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(menu, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);  // the rows, in a taller one
  tags::tag(menu, tags::Kind::widget);

  for (const MenuItem& item : items) {
    lv_obj_t* row = make_menu_row(menu, item);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);  // a disabled row eats its tap
    if (!item.is_enabled) {
      lv_obj_remove_style(row, nullptr, LV_STATE_PRESSED);
      continue;
    }
    internal::set_on_tap(row, [close, on_tap = item.on_tap] {
      const std::function<void()> call = on_tap;
      close();
      if (call) call();
    });
  }
}

}  // namespace ui_kit
