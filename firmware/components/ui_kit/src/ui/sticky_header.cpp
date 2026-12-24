// make_list_header, make_sticky_headers, place_sticky_header: a scrolling list's section headers, the top one pinned
// (owner 2026-12-14; iOS plain list).
#include <algorithm>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ui_kit/roles.h"
#include "ui_kit/tokens.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// What the pinned copy follows, owned by the list (freed with it).
struct Sticky {
  std::vector<lv_obj_t*> headers;  // in the list's flow, top to bottom
  std::vector<std::string> texts;
  std::vector<lv_color_t> colors;  // each header's words' colour (the late one orange)
  lv_obj_t* pinned = nullptr;
  lv_obj_t* pinned_label = nullptr;
};

// Each list's, freed with it (LV_EVENT_DELETE).
std::unordered_map<const lv_obj_t*, Sticky>& get_registry() {
  static std::unordered_map<const lv_obj_t*, Sticky> registry;
  return registry;
}

Sticky* get_sticky(const lv_obj_t* scroller) {
  auto found = get_registry().find(scroller);
  return found == get_registry().end() ? nullptr : &found->second;
}

}  // namespace

lv_obj_t* make_list_header(lv_obj_t* parent, std::string_view text, Tone tone) {
  lv_obj_t* box = stack(parent, Gap::paragraph);
  lv_obj_set_width(box, LV_PCT(100));
  lv_obj_t* label = paragraph(box, kListHeaderRole, text, tone);
  set_inset_sides(label, Inset::card);
  return box;
}

void place_sticky_header(lv_obj_t* scroller) {
  const Sticky* sticky = get_sticky(scroller);
  if (sticky == nullptr || sticky->pinned == nullptr) return;
  lv_area_t list;
  lv_obj_get_coords(scroller, &list);
  const int32_t top = list.y1 + lv_obj_get_style_pad_top(scroller, LV_PART_MAIN);
  std::optional<size_t> current;
  for (size_t index = 0; index < sticky->headers.size(); ++index) {
    lv_area_t header;
    lv_obj_get_coords(sticky->headers[index], &header);
    if (header.y1 <= top) current = index;
  }
  lv_area_t at_top{};
  if (current) lv_obj_get_coords(sticky->headers[*current], &at_top);
  if (!current || at_top.y1 == top) {  // no header scrolled past the edge yet, or it stands there itself
    lv_obj_add_flag(sticky->pinned, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  int32_t wanted = top;
  if (*current + 1 < sticky->headers.size()) {
    // A header labels only its own rows (UX review 2026-12-14): it leaves with its group's last row, the item right
    // before the next header, so it never stands over the next group (the gap between the groups included).
    lv_obj_t* next = sticky->headers[*current + 1];
    lv_obj_t* last_row = lv_obj_get_child(lv_obj_get_parent(next), static_cast<int32_t>(lv_obj_get_index(next)) - 1);
    lv_area_t group_end;
    lv_obj_get_coords(last_row, &group_end);
    wanted = std::min(top, group_end.y2 - lv_obj_get_height(sticky->pinned));
  }
  if (wanted + lv_obj_get_height(sticky->pinned) <= top) {  // its group has scrolled away
    lv_obj_add_flag(sticky->pinned, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(sticky->pinned, LV_OBJ_FLAG_HIDDEN);
  set_text(sticky->pinned_label, sticky->texts[*current]);
  lv_obj_set_style_text_color(sticky->pinned_label, sticky->colors[*current], 0);
  // A floating child sits at its parent's top plus its own y (no padding, no scroll): moved by the difference.
  lv_area_t now;
  lv_obj_get_coords(sticky->pinned, &now);
  if (now.y1 != wanted) {
    lv_obj_set_y(sticky->pinned, lv_obj_get_style_y(sticky->pinned, LV_PART_MAIN) + wanted - now.y1);
    lv_obj_update_layout(sticky->pinned);
  }
}

void make_sticky_headers(lv_obj_t* scroller, std::vector<lv_obj_t*> headers) {
  if (headers.empty()) return;
  Sticky* sticky = &(get_registry()[scroller] = Sticky{});
  sticky->headers = std::move(headers);
  for (lv_obj_t* header : sticky->headers) {
    lv_obj_t* label = lv_obj_get_child(header, 0);
    sticky->texts.emplace_back(lv_label_get_text(label));
    sticky->colors.push_back(lv_obj_get_style_text_color(label, LV_PART_MAIN));
  }
  // The pinned copy: the page's colour behind it, so the rows pass under it, as wide as the list (the cards' shadows
  // pass under it too), Gap::in_group of room under its words; its words where the headers' are.
  sticky->pinned = make_list_header(scroller, sticky->texts.front());
  sticky->pinned_label = lv_obj_get_child(sticky->pinned, 0);
  lv_obj_add_flag(sticky->pinned, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_style_pad_bottom(sticky->pinned, gap(Gap::in_group), 0);
  lv_obj_set_style_bg_color(sticky->pinned, kColorBackground, 0);
  lv_obj_set_style_bg_opa(sticky->pinned, LV_OPA_COVER, 0);
  lv_obj_update_layout(scroller);
  lv_obj_set_width(sticky->pinned, lv_obj_get_width(scroller));
  lv_area_t list;
  lv_area_t box;
  lv_obj_get_coords(scroller, &list);
  lv_obj_get_coords(sticky->pinned, &box);
  lv_obj_set_x(sticky->pinned, lv_obj_get_style_x(sticky->pinned, LV_PART_MAIN) + list.x1 - box.x1);
  lv_obj_update_layout(sticky->pinned);
  lv_area_t words;
  lv_area_t words_in_place;
  lv_obj_get_coords(sticky->pinned_label, &words);
  lv_obj_get_coords(lv_obj_get_child(sticky->headers.front(), 0), &words_in_place);
  lv_obj_set_style_pad_left(sticky->pinned, words_in_place.x1 - words.x1, 0);
  lv_obj_add_event_cb(scroller, [](lv_event_t* e) { place_sticky_header(lv_event_get_target_obj(e)); },
                      LV_EVENT_SCROLL, nullptr);
  lv_obj_add_event_cb(
      scroller,
      [](lv_event_t* e) { get_registry().erase(lv_event_get_target_obj(e)); },
      LV_EVENT_DELETE, nullptr);
  place_sticky_header(scroller);
}

}  // namespace ui_kit
