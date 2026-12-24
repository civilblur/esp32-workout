// make_notice: the notice card (spec "Notice card"). The cause's icon in a column as wide as the icon, as tall as
// line 1 (centred on it), Gap::icon_text, then the lines: line 1 (body), line 2 (caption, Gap::paragraph under it).
//
//   y 0   ┌──────────────────────────────────────────────┐
//     20  │  [wifi_off]  Inget Wi-Fi                     │  line 1, 20–46
//     46  │              Uppdaterad 07:27 · Tiderna …    │  line 2, 46–68
//     88  └──────────────────────────────────────────────┘
//
// On the big countdown (max_lines 2, owner 2026-12-05) SL's header (at most max_lines − 1 lines, at most 2) and text
// share the lines; when anything is cut, its last line ends in "…" and "Visa detaljer" (a plain text button, Size::touch tall) under the
// lines opens make_notice_sheet with the whole text, as does a tap on the card.
#include <algorithm>
#include <span>
#include <string>
#include <vector>

#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/warning_panel_plan.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSlTextLines = 2;
constexpr int32_t kMaxHeaderLines = 2;
constexpr lv_opa_t kPressedOpa = LV_OPA_50;
constexpr lv_opa_t kDimOpa = LV_OPA_60;  // the screen under the sheet, as under an alert

Tone get_kind_tone(NoticeKind kind) {
  // Grey for a warning or a problem: red is kept for a past leave time (A20).
  return kind == NoticeKind::info ? Tone::accent : Tone::quiet;
}

struct NoticeParts {
  lv_obj_t* lines = nullptr;     // the column of the notice's lines
  lv_obj_t* title = nullptr;     // line 1's words
  lv_obj_t* sl_label = nullptr;  // SL's text, when there is no detail
};

// The cause's icon, beside a body line: the animated Wi-Fi icon for the Wi-Fi retry, else the glyph (the warning's
// triangle yellow, the rest in the kind's tone).
void make_notice_icon(lv_obj_t* parent, const NoticeContent& content) {
  if (content.is_wifi_animated) {
    make_animated_wifi(parent, get_kind_tone(content.kind));
    return;
  }
  const char* glyph = content.icon != nullptr ? content.icon : kIconWarning;
  const Tone tone = glyph == kIconWarning ? Tone::warning : get_kind_tone(content.kind);
  icon(parent, glyph, Role::body, content.icon_tone.value_or(tone));
}

// The icon and the two lines, in box (a notice card, or a card the notice is the first row of).
NoticeParts fill_notice(lv_obj_t* box, const NoticeContent& content) {
  lv_obj_t* row = line(box, Gap::icon_text);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_t* icon_cell = internal::make_box(row);
  lv_obj_set_height(icon_cell, line_box(Role::body));
  lv_obj_set_flex_flow(icon_cell, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(icon_cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(icon_cell, tags::Kind::widget);
  make_notice_icon(icon_cell, content);

  NoticeParts parts;
  parts.lines = stack(row, Gap::paragraph);
  lv_obj_set_width(parts.lines, 0);
  lv_obj_set_flex_grow(parts.lines, 1);
  lv_obj_t* first = line(parts.lines, Gap::in_line);
  lv_obj_set_width(first, LV_PCT(100));
  lv_obj_set_flex_align(first, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  if (content.line_mark) {
    make_ride_mark(first, *content.line_mark);
  } else if (content.has_line) {
    make_line_badge(first, content.line_color, content.line_number, Role::body);
  }
  const bool wraps = content.shows_all_sl_text || content.max_lines > 0;  // the big countdown and its sheet
  if (content.is_sl_text && wraps) {
    parts.title = paragraph(first, Role::body, content.text.primary);  // SL's header, wrapping
    lv_obj_add_flag(parts.title, kSlTextFlag);
  } else if (content.is_sl_text) {
    parts.title = text_cut(first, Role::body, content.text.primary);
  } else {
    parts.title = text(first, Role::body, content.text.primary);
  }
  if (content.is_sl_text) {
    lv_obj_set_width(parts.title, 0);
    lv_obj_set_flex_grow(parts.title, 1);
  }
  if (!content.detail.primary.empty()) {
    paragraph(parts.lines, Role::caption, content.detail.primary);
  } else if (!content.sl_text.empty()) {
    parts.sl_label = paragraph(parts.lines, Role::caption, content.sl_text);
    lv_obj_add_flag(parts.sl_label, kSlTextFlag);
    if (!wraps) {
      lv_label_set_long_mode(parts.sl_label, LV_LABEL_LONG_DOT);  // SL's text may end in "…" after two lines
      lv_obj_set_style_max_height(parts.sl_label, kSlTextLines * line_box(Role::caption), 0);
    }
  }
  return parts;
}

// iOS's plain text button: the accent-coloured words at the lines' left edge, Size::touch tall (the hit area).
void make_text_button(lv_obj_t* parent, const BilingualText& words, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, LV_SIZE_CONTENT, size(Size::touch));
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_opa(button, kPressedOpa, LV_STATE_PRESSED);
  tags::tag(button, tags::Kind::widget);
  text(button, Role::button, words.primary);
  internal::set_on_tap(button, std::move(on_tap));
}

// The big countdown's cap: SL's header in at most 2 lines, then SL's text in what is left of max_lines, each cut with
// "…"; when anything was cut, "Visa detaljer" under the lines and the whole card open the sheet. Returns whether cut.
bool cap_lines(lv_obj_t* box, const NoticeParts& parts, const NoticeContent& content) {
  lv_obj_update_layout(lv_obj_get_screen(box));
  bool is_cut = false;
  int32_t header_lines = 1;
  if (content.is_sl_text) {
    const int32_t width = lv_obj_get_content_width(parts.title);
    const std::string header =
        fit_lines(Role::body, content.text.primary, width, std::min(kMaxHeaderLines, content.max_lines - 1));
    is_cut = header != content.text.primary;
    set_text(parts.title, header);
    header_lines = count_lines(Role::body, header, width);
  }
  if (parts.sl_label != nullptr) {
    const std::string sl_text = fit_lines(Role::caption, content.sl_text, lv_obj_get_content_width(parts.sl_label),
                                          content.max_lines - header_lines);
    is_cut = is_cut || sl_text != content.sl_text;
    set_text(parts.sl_label, sl_text);
  }
  if (is_cut && content.on_details) {
    make_text_button(parts.lines, content.details_label, content.on_details);
    internal::set_on_tap(box, content.on_details);
  }
  return is_cut;
}

}  // namespace

// The warning row's button's touch area above and below the row (review since RAM, Minor): LVGL 9.2's
// lv_indev_search_obj only looks into an object's children where the point is on the object, unless it has
// LV_OBJ_FLAG_OVERFLOW_VISIBLE, and then within its ext draw size. So the row and its containers up to its card, a scrolling list or the screen get it
// (they draw nothing outside themselves, so nothing shows differently); never the card, the list or the screen.
static void reach_past_row(lv_obj_t* row) {
  std::vector<lv_obj_t*> chain{row};
  for (lv_obj_t* obj = lv_obj_get_parent(row); obj != nullptr; obj = lv_obj_get_parent(obj)) {
    const tags::Tag* tag = tags::get_tag(obj);
    const bool is_card = tag != nullptr && tag->kind == tags::Kind::card;
    if (is_card || lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) || lv_obj_get_parent(obj) == nullptr) break;
    chain.push_back(obj);
  }
  for (lv_obj_t* obj : chain) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    // The search grows an overflowing object's area by its ext draw size only: the touch area's reach.
    lv_obj_add_event_cb(
        obj, [](lv_event_t* e) { lv_event_set_ext_draw_size(e, size(Size::touch) - line_box(Role::button)); },
        LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj);
  }
}

lv_obj_t* make_warning_panel(lv_obj_t* parent, const WarningPanelContent& content) {
  // One row, a body line tall (owner 2026-12-09): the most important warning's icon, badge and header cut to fit, then
  // "Visa detaljer" / "Visa 1 till" at the right (beside a trip state the ⚠ alone); a tap on either opens the sheet. The button's touch area reaches
  // Size::touch over the gap above the row (the ring's free corner): the row keeps the ring at its full size.
  lv_obj_t* panel = line(parent, Gap::in_line);
  lv_obj_set_size(panel, LV_PCT(100), line_box(Role::body));
  lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  const bool has_state = !content.state_text.empty();
  const WarningPanelPlan plan = get_warning_panel_plan(content.items.size(), has_state);
  if (has_state) {
    // The trip state first (spec §8): the items all behind the button, the ⚠ alone (get_warning_panel_plan).
    lv_obj_t* state = text_cut(panel, Role::body, content.state_text, Tone::delayed);
    lv_obj_set_width(state, 0);
    lv_obj_set_flex_grow(state, 1);
  } else if (plan.listed > 0) {
    const NoticeContent& item = content.items.front();
    lv_obj_t* words = line(panel, Gap::icon_text);
    lv_obj_set_width(words, 0);
    lv_obj_set_flex_grow(words, 1);
    make_notice_icon(words, item);
    if (item.line_mark) {
      make_ride_mark(words, *item.line_mark);
    } else if (item.has_line) {
      make_line_badge(words, item.line_color, item.line_number, Role::body);
    }
    lv_obj_t* header = text_cut(words, Role::body, item.text.primary);
    lv_obj_set_width(header, 0);
    lv_obj_set_flex_grow(header, 1);
  }
  lv_obj_t* button = internal::make_box(panel);
  lv_obj_set_size(button, LV_SIZE_CONTENT, line_box(Role::button));
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  // Beside a trip state the warning row's icon alone, in the warning colour (the button opens SL's warnings, not the
  // state's). Its touch area reaches Size::touch tall past the 26 px row (lv_obj_set_ext_click_area below; LVGL looks
  // into a child outside its parent only through LV_OBJ_FLAG_OVERFLOW_VISIBLE, reach_past_row).
  if (plan.is_icon_button) {
    make_notice_icon(button, content.items.front());
  } else {
    text(button, Role::button, (plan.counts ? content.more_label : content.details_label).primary);
  }
  lv_obj_set_style_opa(button, kPressedOpa, LV_STATE_PRESSED);
  lv_obj_set_ext_click_area(button, size(Size::touch) - line_box(Role::button));
  reach_past_row(panel);
  tags::tag(button, tags::Kind::widget);
  if (content.on_details) {
    internal::set_on_tap(button, content.on_details);
    internal::set_on_tap(panel, content.on_details);
  }
  set_layout_key(panel, "warning_row");
  return panel;
}

lv_obj_t* make_notice(lv_obj_t* parent, const NoticeContent& content) {
  lv_obj_t* box = card(parent, CardKind::notice);
  const NoticeParts parts = fill_notice(box, content);
  const bool has_sl_text = content.detail.primary.empty() && !content.sl_text.empty();
  if (!has_sl_text) {
    set_layout_key(box, "notice");  // two lines, 88 px
  } else if (content.max_lines > 0) {
    set_layout_key(box, cap_lines(box, parts, content) ? "notice_sl_capped" : "notice_sl_whole");
  } else {
    set_layout_key(box, content.shows_all_sl_text ? "notice_sl_all" : "notice_sl_text");
  }
  return box;
}

void make_notice_row(lv_obj_t* card_obj, const NoticeContent& content) { fill_notice(card_obj, content); }

// One notice in the sheet (owner 2026-12-13: "too small and unclear"): the cause's icon beside the header (heading,
// SL's or SMHI's words wrapping, never cut), the text under it in reading (normal colour, a 1.5 line), then each
// section's title (title) with Gap::between_cards above it over its text.
static void make_sheet_notice(lv_obj_t* parent, const NoticeContent& content) {
  lv_obj_t* box = card(parent, CardKind::notice);
  lv_obj_t* row = line(box, Gap::icon_text);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* icon_cell = internal::make_box(row);
  lv_obj_set_height(icon_cell, line_box(Role::heading));
  lv_obj_set_flex_flow(icon_cell, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(icon_cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(icon_cell, tags::Kind::widget);
  make_notice_icon(icon_cell, content);

  lv_obj_t* lines = stack(row, Gap::in_group);
  lv_obj_set_width(lines, 0);
  lv_obj_set_flex_grow(lines, 1);
  lv_obj_t* first = line(lines, Gap::in_line);
  lv_obj_set_width(first, LV_PCT(100));
  lv_obj_set_flex_align(first, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  if (content.line_mark || content.has_line) {
    // The line's mark centred on the header's first line.
    lv_obj_t* mark_cell = internal::make_box(first);
    lv_obj_set_size(mark_cell, LV_SIZE_CONTENT, line_box(Role::heading));
    lv_obj_set_flex_flow(mark_cell, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mark_cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tags::tag(mark_cell, tags::Kind::widget);
    if (content.line_mark) {
      make_ride_mark(mark_cell, *content.line_mark);
    } else {
      make_line_badge(mark_cell, content.line_color, content.line_number, Role::body);
    }
  }
  lv_obj_t* header = paragraph(first, Role::heading, content.text.primary);
  lv_obj_set_width(header, 0);
  lv_obj_set_flex_grow(header, 1);
  if (content.is_sl_text) lv_obj_add_flag(header, kSlTextFlag);
  const auto add_text = [lines](const std::string& words, bool is_sl_text) {
    lv_obj_t* label = paragraph(lines, Role::reading, words);
    if (is_sl_text) lv_obj_add_flag(label, kSlTextFlag);
  };
  if (!content.detail.primary.empty()) add_text(content.detail.primary, false);
  if (!content.sl_text.empty()) add_text(content.sl_text, true);
  for (const NoticeContent::Section& section : content.sections) {
    lv_obj_t* title = paragraph(lines, Role::title, section.title);
    lv_obj_add_flag(title, kSlTextFlag);
    set_gap_before(title, Gap::between_cards);
    add_text(section.text, true);
  }
  set_layout_key(box, "notice_sl_all");
}

NoticeSheet make_notice_sheet(lv_obj_t* screen, std::span<const NoticeContent> contents, const SheetBar& top,
                              std::function<void()> on_close) {
  lv_obj_t* dim = internal::make_box(screen);
  lv_obj_add_flag(dim, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE));  // a tap outside
  lv_obj_set_size(dim, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(dim, kColorBackground, 0);
  lv_obj_set_style_bg_opa(dim, kDimOpa, 0);
  tags::tag(dim, tags::Kind::widget);
  const auto close = [dim, on_close = std::move(on_close)] {
    lv_obj_delete_async(dim);
    if (on_close) on_close();
  };
  internal::on_event(dim, LV_EVENT_CLICKED, [dim, close](lv_event_t* e) {
    if (lv_event_get_target(e) == dim) close();
  });

  // The sheet from the screen's top: as tall as its content, scrolling only past the screen's height. Its top bar is
  // the screen's own, in its place (owner 2026-12-09): "‹ Tillbaka" closes the sheet, the clock stays at the centre.
  lv_obj_t* sheet = stack(dim, Gap::paragraph);
  lv_obj_set_style_max_height(sheet, LV_PCT(100), 0);
  lv_obj_set_style_pad_bottom(sheet, inset(Inset::screen), 0);
  // No box of its own (orchestrator 2026-12-13: a second frame showed behind the card): the dimmed screen is its
  // background, and only its notice cards are lifted (their card shadow in light mode).
  lv_obj_add_flag(sheet, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_scroll_dir(sheet, LV_DIR_VER);
  NoticeSheet result{.layer = dim, .clock = make_clock_bar(sheet, top.clock_text, top.back_label, close).clock};

  lv_obj_t* cards = stack(sheet, Gap::between_cards);
  set_inset_sides(cards, Inset::screen);
  for (const NoticeContent& content : contents) make_sheet_notice(cards, content);
  return result;
}

}  // namespace ui_kit
