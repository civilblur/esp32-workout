#pragma once
// The layout system's API (docs/superpowers/specs/2026-12-03-layout-system.md): screens name a type role for every
// text and a spacing role for every distance, never a font, a size or a pixel value. Every role maps to one token in
// one place, src/ui/roles.cpp; tools/check_roles.py fails a direct token or pixel use anywhere else in components/.
//
// A text made here is exactly its role's line box tall (one line), its text centred in it; wrapped lines step by the
// line box. Every object made here is tagged (ui_kit/layout_tags.h) so the simulator's checks can measure it.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "lvgl.h"

namespace ui_kit {

// The type roles (the SIBYL scale, Saira: font px / line box / weight / tracking). label, button and title are shown
// upper case (ui_kit/text_case.h); the text given stays as it is.
enum class Role {
  label,    // status clock, headers, footers, tab labels: 12/16, 500, +2, UPPER, secondary colour
  body,     // paragraphs, a row's value: 16/22, 400
  item,     // a list row's title, fields, the nav bar title: 20/26, 400
  button,   // buttons and the back label: 15/20, 500, +2, UPPER, accent
  title,    // a screen's one message: 28/32, 300, +1, UPPER
  readout,  // a big figure: 44/44, 300, tabular digits
  numeral,  // DESIGN-LANGUAGE's hero: the boot screen's coefficient, HOME's THIS WEEK; 96/96, 300, tabular digits and
            // "-" only
  tag,      // a Japanese tag beside a label (DESIGN-LANGUAGE "Bilingual labels"): 12/16, Noto Sans JP 400, secondary
};

// A text's colour, by meaning. normal is the role's own colour (the label colour, or secondary for label, accent for button); one state never changes a role, only its tone.
enum class Tone {
  normal,
  quiet,   // the secondary label colour on a line whose role is label-coloured
  label,   // the label colour on a line whose role is secondary
  accent,  // accent_text: links, plain buttons, the selected tab
  warn,    // warn: a heads-up or a refusal
};

// The spacing roles (8 px grid).
enum class Gap {
  paragraph,       // 0: lines of one text
  tight,           // 4: named pairs (a dot and its number, a header and its block)
  in_line,         // 8: parts of one line
  icon_text,       // 8: an icon before words
  in_group,        // 8: lines and items inside one group
  columns,         // 16: a left column and its value slot
  between_cards,   // 16: grouped lists and a page's blocks
  between_groups,  // 24: a heading and the block under it
  between_sections,  // 32: the default between a page's sections (grouped lists, a section header): twice
                     // between_cards (owner 2026-12-08; every page, owner 2026-12-10)
  under_bar,       // 8: a bar and the content beside it
  under_header,    // 12: a header to the first label; a title to its body; a divider's sides
};

// screen 20 (kMargin), card 20 (the sides of a list's footer and slider row).
enum class Inset { screen, card };

// Fixed sizes.
enum class Size {
  row,           // 56: a one-line list row, a button
  row_two_line,  // 72
  bar,           // 56: nav bar, tab bar
  status_bar,    // 32: the line inside it
  touch,         // 48: the smallest thing a finger must hit
  radius,        // 0
  icon,          // 24: an icon beside a body line (roles.h icon), its box
  control,       // 44: - and +, up and down, the how-to and other glyph targets (touched over 48)
  stepper_value,       // 64: the value between a stepper's buttons
  stepper_value_wide,  // 76: the same, wide
  session_list,  // 184: the session screen's exercise list
  session_bar,   // 48: the session screen's bar
  layer_header,  // 56: a layer's header, and its close target
  split_chevron, // 56: a split button's menu part
  log_button,    // 56: the split button
  switch_row,    // 48: STATS' row of 42 px switches, touched over 48
  muscle_row,    // 24: a muscle group's row on STATS
  muscle_name,   // 104: its name
  muscle_value,  // 40: its LAST and AVG
  figure_row,    // 24: the muscle figure in a session row
  figure_routine,  // 29: the muscle figure in a routine's row
  figure_choice,  // 22: the muscle figure in a layer's row
  figure_title,  // 48: the muscle figures beside the exercise editor's title
  picture,       // 232: the how-to picture
  note_field,    // 86: a three-line text field
  code_box,      // 52: one digit of a code being typed
};

int32_t gap(Gap gap);
int32_t inset(Inset inset);
int32_t size(Size size);
// The role's line box: 16, 20, 22, 26, 32 or 44 px.
int32_t line_box(Role role);
// How wide text is in the role's font (letter spacing included), for the rare decision a screen makes on width.
int32_t text_width(Role role, std::string_view text);
// The colour a tone gives a text of role.
lv_color_t text_color(Role role, Tone tone);
// ---- Text ----

// One line, as wide as its text, its role's line box tall.
lv_obj_t* text(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// Full width (change it with a width or flex grow), wrapping by the line box; never cut.
lv_obj_t* paragraph(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// One line, full width (change it with a width or flex grow), cut when too long: only for the user's own
// text (names), which may be cut (kSlTextFlag is set). The app's one cut (UX review 2026-12-09; ui_kit/text_fit.h),
// also a list row's title and value: line breaks ("\n", "\r") shown as one space, then the longest prefix that fits,
// its trailing spaces, commas, periods, colons, "/", "(", "-", "–", "·" and "→" trimmed (again and again), then the
// one "…" (U+2026), never LVGL's "...". The whole text is kept: the label fits it again when its size changes and in
// set_text.
lv_obj_t* text_cut(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// The user's own text cut to at most max_lines lines of width_px in role: text itself when it fits, else its longest
// start with "…" after it. For a wrapped title (give it to a paragraph marked kSlTextFlag).
std::string fit_lines(Role role, std::string_view text, int32_t width_px, int32_t max_lines);
// Whether label (text_cut's, or a list row's title or value line) shows its text cut with "…".
bool is_cut(lv_obj_t* label);
// Changes the text and tone of a label made by text, paragraph or text_cut.
void set_text(lv_obj_t* label, std::string_view text);
void set_tone(lv_obj_t* label, Tone tone);

// One part of a mixed line: its words, its tone, and its own role when it differs from the line's (a small unit after
// a figure); parts share one baseline, the line role's even when no part is in it (a word on a figure's line).
struct TextPart {
  std::string text;
  Tone tone = Tone::normal;
  std::optional<Role> role = std::nullopt;
  bool is_struck = false;
};
enum class TextLineWidth {
  fit,   // as wide as its text
  fill,  // the parent's width (change it with a width or flex grow); ends in "…" when too long
};
lv_obj_t* text_line(lv_obj_t* parent, Role role, std::span<const TextPart> parts,
                    TextLineWidth width = TextLineWidth::fit);

// An icon (ui_kit/icons.h) beside a text of role: 24 px in a 24 px box, in the role's colour or the tone's.
lv_obj_t* icon(lv_obj_t* parent, const char* glyph, Role beside, Tone tone = Tone::normal);

// ---- Containers ----

// A flex column (full width) and a flex row (as wide as its content, its items centred on one another), their items
// gap apart. Change the alignment with lv_obj_set_flex_align, the width with LV_PCT or a flex grow.
lv_obj_t* stack(lv_obj_t* parent, Gap gap);
lv_obj_t* line(lv_obj_t* parent, Gap gap);
// A flex row that wraps, items gap apart both ways.
lv_obj_t* wrap(lv_obj_t* parent, Gap gap);
// The gap before obj in its stack is gap instead of the stack's own.
void set_gap_before(lv_obj_t* obj, Gap gap);
// A container's padding on the screen's sides (Inset::screen) or a card's (Inset::card), all four or the sides only.
void set_inset(lv_obj_t* obj, Inset inset);
void set_inset_sides(lv_obj_t* obj, Inset inset);
// Padding at a bar's edge: under_bar at the top and the bottom of a column between bars.
void set_edges(lv_obj_t* obj, Gap top, Gap bottom);

// The padding at obj's left edge is gap (a bar whose first item is a glyph in its own box).
void set_left_edge(lv_obj_t* obj, Gap left);

// An empty box that takes the rest of its stack, for another slice to fill; the gap check measures its own edges.
lv_obj_t* make_slot(lv_obj_t* parent);

// A 1 px separator line, full width.
lv_obj_t* separator(lv_obj_t* parent);

// Lays the screen out until nothing moves: a wrapping row learns its width only in the first pass, and the box around
// it its height in the next. Call before measuring.
void settle_layout(lv_obj_t* screen);

// A text_line's parts. False, with nothing changed, when their roles differ (another count of parts in the line's own
// role is laid out in place).
bool update_text_line(lv_obj_t* line, std::span<const TextPart> parts);

// The layout key the simulator records for obj (layout_tags.h).
void set_layout_key(lv_obj_t* obj, std::string_view key);

}  // namespace ui_kit
