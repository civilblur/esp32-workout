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

// The type roles in 7 sizes (16, 20, 26, 52, 60, 64, 140 px).
enum class Role {
  title,                // nav bar title, the day-off card's date line: Headline 20/26 SemiBold
  heading,              // a screen's one message, an alert's title: Title 2 26/34 SemiBold
  date_line,            // the status bar's date and "Nu 07:31": Body 20/26
  body,                 // a list row's title, a notice's first line, paragraphs, fields: Body 20/26
  quiet,                // a row's value, the card's time line and later line: Body 20/26, secondary
  caption,              // headers and footers, a notice's second line, chip words, tab labels: Footnote 16/22
  trip_strip,           // the trip strip everywhere: Headline 20/26 SemiBold
  countdown_word,       // "Gå om", "Gå", "Gå nu", "min", "Inställd" around a value: Body 20/26, secondary
  big_value,            // the value of a value block: 64/50 Inter Bold, tabular digits
  compact_value,        // the value of the compact form's block: Title 2 26/34 SemiBold, countdown colour
  big_countdown_value,  // the big countdown's minutes without a notice: 140/108 Inter Bold
  row_value,            // a Tidtabell row's number, "min" beside it (owner 2026-12-10): 60/46 Inter Bold, tabular digits
  row_word,             // leave now's "Gå" in a row value's place (owner 2026-12-13): 60/57 Inter Bold, green
  ring_word,            // leave now's "Gå" in the big countdown's number's place (owner 2026-12-13): 140/131, green
  ring_text,            // the ring's value text ("Gå nu", "21h" / "32min"): 64/64 Inter Bold letters (owner 2026-12-09)
  ring_state,           // the ring's state word ("Inställd resa", red): 52/52 Inter Bold letters (owner 2026-12-13:
                        // the largest size whose ink clears the 254 ring in both languages)
  button,               // buttons and the back label: Body 20/26
  reading,              // the notice sheet's text (owner 2026-12-13: larger and clearer, readable from about 1 m): Body
                        // 20 with a 30 px line, label colour
};

// A text's colour, by meaning. normal is the role's own colour (label, or secondary for quiet, caption and
// countdown_word); one state never changes a role, only its tone.
enum class Tone {
  normal,
  quiet,            // the secondary label colour on a line whose role is label-coloured ("Nu" before "07:31")
  label,            // the label colour on a line whose role is secondary ("Gå nu", the walk time's figure)
  old_data,         // grey: offline data (G3), the whole card
  past_leave_time,  // red: past the leave time (A7, A20)
  accent,           // blue: links, plain buttons, the selected tab
  on_fill,          // white on a filled button
  destructive,      // red text of a deleting button
  positive,         // green: it worked ("Ansluten till Hemma")
  delayed,          // red: a delayed departure's new time and "Försenad 4 min" (A8, A20)
  warning,          // yellow: the warning icon of an SL notice or disruption (A20), and SMHI's yellow warning
  warning_orange,   // orange: SMHI's orange warning's triangle, the bright orange (the weather card and its dialog)
  warning_red,      // red: SMHI's red warning's triangle, the bright red
  warning_orange_text,  // SMHI's orange warning's line on the weather card: a deeper orange, 4.5:1 in both appearances
  warning_red_text,     // SMHI's red warning's line on the weather card: 4.5:1 in both appearances
};

// The spacing roles (8 px grid).
enum class Gap {
  paragraph,       // 0: lines of one text
  tight,           // 4: named pairs (walk figure + minutes, dot + number, a header and its block)
  in_line,         // 8: parts of one line (strip parts, the time and its bar)
  icon_text,       // 8: an icon before words
  in_group,        // 8: lines and items inside one card or group
  columns,         // 16: a card's left column and its value slot
  between_cards,   // 16: cards, grouped lists, the notice card and the first card
  between_groups,  // 24: a heading and the block under it
  between_sections,  // 32: the default between a page's sections (grouped lists, a section header): twice
                     // between_cards (owner 2026-12-08; every page, owner 2026-12-10)
  under_bar,       // 8: a bar and the content beside it
};

// screen 16, card 20 (a card's sides, and top and bottom), commute_card_ver 16 (the Resväg card's top and bottom only:
// owner 2026-12-13; its sides stay Inset::card), weather_card_ver 9 (the weather card's top and bottom: Size::weather_row
// less the icon, halved; owner 2026-12-13 evening: "less padding, same row height").
// weather_card_top_2 and weather_card_bottom_2: the two-line weather card's, measured ink to edge (owner 2026-12-13:
// "top and bottom padding equal").
enum class Inset { screen, card, commute_card_ver, weather_card_ver, weather_card_top_2, weather_card_bottom_2 };

// Fixed sizes.
enum class Size {
  row,           // 56: a one-line list row, a button
  row_two_line,  // 72
  bar,           // 56: nav bar, tab bar
  status_bar,    // 40
  touch,         // 48: the smallest thing a finger must hit
  value_slot,    // 187: the widest value or word of a value block, computed from the fonts
  compact_slot,  // the compact block's widest value or word, computed from the fonts
  time_bar,      // 4
  accent_bar,    // 4: the Resväg card's accent bar's width (spec "Resväg card")
  ring,          // 320: the big countdown's ring without a notice
  ring_stroke,   // 12
  radius,        // 12
  event_art,     // 112: the day's picture on every screen (the event band), one size (owner 2026-12-13: 160 was too large)
  icon,          // 24: an icon beside a body line (roles.h icon), its box
  icon_large,    // 48: an icon on its own, the weather card's weather icon
  weather_row,   // 66: the weather card's one line (owner 2026-12-13: about half a Resväg card; v2: the same height)
  fade,          // 24: a scrolling list's faded bottom edge (fade_bottom)
  logo,          // 112: the logo on the start-up screen (GLOSSARY "Logo")
  loading_bar,   // 160: the start-up screen's loading bar's width (Size::time_bar tall)
  line_chip_radius,    // 4: a line chip's corners (GLOSSARY "Line chip": the line number on its colour, Apple Maps'
                       // transit look; owner 2026-12-10)
  line_chip_icon_gap,  // 4: a ride's vehicle mark and its line chip, measured ink to ink (owner 2026-12-10: gaps
                       // between what is drawn, not between the icons' square boxes)
  route_chevron_gap,   // 8: the route's "›" and its neighbours on each side, ink to ink (owner 2026-12-10: "reduce
                       // the amount of gap between the chevron")
  timeline_time_gap,   // 8: a timeline step's time and its mark, ink to ink (the big countdown, GLOSSARY "Timeline")
  ring_word_lean,      // 4: the ring's "Gå" moved this far LEFT of its ink's middle, an owner-tuned optical offset
                       // (owner 2026-12-13, on the board: "Gå" centred on its ink, and 4 px right of it, both looked
                       // right of centre; the small å with its ring reads as the word's right half).
};

int32_t gap(Gap gap);
int32_t inset(Inset inset);
int32_t size(Size size);
// The role's line box: 22, 26, 34, 50 or 108 px.
int32_t line_box(Role role);
// How wide text is in the role's font (letter spacing included), for the rare decision a screen makes on width.
int32_t text_width(Role role, std::string_view text);
// A name in parts that does not fit width_px on one line: a festival's trailing " (…)" (its Chinese name) and the
// combined picture's " · " (BD7: "Eriks födelsedag · Första advent"). The same text with a line break in place of the
// space before the "(" and before each "·" (the "·" then starts the next part's line, tied to it by a no-break space,
// never ending a line), so each part starts a line. The text itself when it fits or has no parts.
std::string wrap_name_parts(Role role, std::string_view text, int32_t width_px);
// The colour a tone gives a text of role.
lv_color_t text_color(Role role, Tone tone);
// How many lines text wraps to in role's font at width_px.
int32_t count_lines(Role role, std::string_view text, int32_t width_px);
// text cut to at most max_lines lines at width_px, at a word when one is near, ending in "…" (U+2026); the text itself
// when it fits.
std::string fit_lines(Role role, std::string_view text, int32_t width_px, int32_t max_lines);

// ---- Text ----

// One line, as wide as its text, its role's line box tall.
lv_obj_t* text(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// Full width (change it with a width or flex grow), wrapping by the line box; never cut.
lv_obj_t* paragraph(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// One line, full width (change it with a width or flex grow), cut when too long: only for SL text and the user's own
// text (names), which may be cut (kSlTextFlag is set). The app's one cut (UX review 2026-12-09; ui_kit/text_fit.h),
// also a list row's title and value: line breaks ("\n", "\r") shown as one space, then the longest prefix that fits,
// its trailing spaces, commas, periods, colons, "/", "(", "-", "–", "·" and "→" trimmed (again and again), then the
// one "…" (U+2026), never LVGL's "...". The whole text is kept: the label fits it again when its size changes and in
// set_text and update_text.
lv_obj_t* text_cut(lv_obj_t* parent, Role role, std::string_view text, Tone tone = Tone::normal);
// Whether label (text_cut's, or a list row's title or value line) shows its text cut with "…".
bool is_cut(lv_obj_t* label);
// Changes the text and tone of a label made by text, paragraph or text_cut.
void set_text(lv_obj_t* label, std::string_view text);
void set_tone(lv_obj_t* label, Tone tone);

// One part of a mixed line: its words, its tone, and its own role when it differs from the line's (the lunar date in
// caption after the zh_hk date); parts share one baseline.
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

// A line kept empty so the lines under it stay in place (the card's time line when the line has stopped).
lv_obj_t* empty_line(lv_obj_t* parent, Role role);

// Marks obj as a room kept for content that may be absent (a card's empty time line, the big countdown's room above
// its ring): the layout check measures the gaps to its edges, not to what it holds, so the room counts the same full
// or empty.
void keep_room(lv_obj_t* obj);

// An icon (ui_kit/icons.h) beside a text of role: 24 px in a 24 px box, in the role's colour or the tone's.
lv_obj_t* icon(lv_obj_t* parent, const char* glyph, Role beside, Tone tone = Tone::normal);
// An icon on its own (an empty state, a setup screen's picture): 48 px.
lv_obj_t* icon_large(lv_obj_t* parent, const char* glyph, Tone tone = Tone::normal);

// ---- Containers ----

// A flex column (full width) and a flex row (as wide as its content, its items centred on one another), their items
// gap apart. Change the alignment with lv_obj_set_flex_align, the width with LV_PCT or a flex grow.
lv_obj_t* stack(lv_obj_t* parent, Gap gap);
lv_obj_t* line(lv_obj_t* parent, Gap gap);
// A flex row that wraps (the stop search's chips), items gap apart both ways.
lv_obj_t* wrap(lv_obj_t* parent, Gap gap);
// The gap before obj in its stack is gap instead of the stack's own (a titled section 24 below the block above it, a
// header's block 4 under it).
void set_gap_before(lv_obj_t* obj, Gap gap);
// The same, measured from the baseline of the text right above obj (text_role: the role of that block's last line), as
// the eye reads it: a header's letters sit gap above the card under it, as far as two cards sit apart (owner
// 2026-12-13), not its line box with the descender room under the letters.
void set_gap_below_text(lv_obj_t* obj, Role text_role, Gap gap);
// A container's padding on the screen's sides (Inset::screen) or a card's (Inset::card), all four or the sides only.
void set_inset(lv_obj_t* obj, Inset inset);
void set_inset_sides(lv_obj_t* obj, Inset inset);
// Padding at a bar's edge: under_bar at the top and the bottom of a column between bars.
void set_edges(lv_obj_t* obj, Gap top, Gap bottom);

enum class CardKind {
  commute,     // one commute's full card
  compact,     // every commute as rows of one card (the compact form), rows tight + 1 px separator + tight apart
  notice,      // the offline notice, a disruption's full text
  day_off,     // the day-off preview
  weather,     // the weather card (a variant, owner 2026-12-13): Inset::card at the sides (the cards' words line up),
               // weather_card_ver at the top and bottom, its lines Gap::paragraph apart
  weather_2,   // the weather card with a second line (SMHI's warning or the umbrella line): weather_card_top_2 and
               // weather_card_bottom_2, so the ink sits as far from the top as from the bottom (owner 2026-12-13)
};
// A card: grouped background, radius 12, Inset::card on all four sides (CardKind::commute: Inset::commute_card_ver
// at the top and bottom), a flex column whose items are in_group apart.
lv_obj_t* card(lv_obj_t* parent, CardKind kind);
// A card's soft elevation shadow (owner 2026-12-13): light mode only, kCardShadowOpa black, kCardShadowBlurPx soft,
// kCardShadowOfsYPx down; nothing in dark. card() and the grouped lists set it. The boxes between the card and its
// scrolling list (or the screen) let the shadow draw past their edges, so no stack cuts it off.
void set_card_shadow(lv_obj_t* box);
// A 1 px separator line, full width (the compact form's rows, the day-off card's skipped days).
lv_obj_t* separator(lv_obj_t* parent);
// The bottom Size::fade of a scrolling list fading into the background, so a row cut at the edge reads as "more below"
// (Task 36 fix round 1). Out of the list's flow and its scrolling; hidden while the list is scrolled to its end or does
// not scroll. Returns the fade.
lv_obj_t* fade_bottom(lv_obj_t* scroller);
// The role of a list's headers over cards (owner 2026-12-14, "a bit larger": one size up from title): Resväg's day
// header and its section headers.
inline constexpr Role kListHeaderRole = Role::heading;
// A scrolling list's section header (owner 2026-12-14; Resväg's "Du kommer i tid"): the day header's look, its words
// in kListHeaderRole at the card inset, in tone (owner 2026-12-14: "Du kommer för sent" orange), in a box (its first
// child the words' label). Returns the box.
lv_obj_t* make_list_header(lv_obj_t* parent, std::string_view text, Tone tone = Tone::normal);
// The list's headers made sticky (iOS plain list, owner 2026-12-14): a copy of the last header scrolled to or past
// the list's top edge pins there, the page's colour behind it so the rows pass under it, and its group's last row (the
// item right before the next header) takes it up and out as it goes, so it never stands over the next group (UX
// review); hidden while that header itself stands at the edge; in the words' colour of the header it copies.
// headers: make_list_header's, top to bottom.
// place_sticky_header places it again (it follows the scroll by itself; call it after the list's layout changed).
void make_sticky_headers(lv_obj_t* scroller, std::vector<lv_obj_t*> headers);
void place_sticky_header(lv_obj_t* scroller);

// ---- Value blocks (GLOSSARY "Value block") ----

// What a value block shows: the word above the value ("Gå om", "Gå nu", "Gå"; may be empty), the value ("13", "07:45",
// "Inställd"), the unit under it ("min"; may be empty), and on the big countdown a change line under the unit.
struct ValueBlock {
  std::string word;
  Tone word_tone = Tone::normal;
  std::string value;
  Tone value_tone = Tone::normal;
  bool is_value_word = false;  // the value is a word ("Inställd"): countdown_word in the value box
  // The value is a value text (GLOSSARY): "Gå nu" or a long countdown's larger part ("1h") in the value's place, in
  // heading (compact_value in the compact form); in the ring in ring_text, "Gå nu" or both parts on two lines
  // ("21h\n32min"); the countdown fonts have digits only (owner 2026-12-09).
  bool is_value_text = false;
  std::string unit;
  Tone unit_tone = Tone::normal;
  std::string change;  // ring only: "Försenad 4 min", "Enligt tidtabell" (quiet) under the unit
  Tone change_tone = Tone::normal;
};
enum class BlockForm {
  full,     // the word box, the 50 px value box and the unit box (26 + 50 + 26), value_slot wide
  compact,  // the same arrangement smaller: word and unit in caption (22), the value in compact_value (34): 78 tall
  ring,     // the big countdown: word, 108 px value, unit, change line, the value on the ring's middle
};
lv_obj_t* value_block(lv_obj_t* parent, const ValueBlock& block, BlockForm form);

// A value card's body (commute, favourites, day-off; spec "Value block"): a grid of the left column (a stack of lines,
// in_group apart, from the top left) and the value slot beside it (Gap::columns), the slot as tall as the content
// (at least the 102 px block, and 8 px past the left column's last line) with the block on its middle.
struct ValueCard {
  lv_obj_t* card;
  lv_obj_t* left;  // add the lines here
  lv_obj_t* slot;  // value_block(slot, block, BlockForm::full)
};
ValueCard value_card(lv_obj_t* parent, CardKind kind);
// The same body inside a card made with card() (the day-off card, which has more under it).
ValueCard value_body(lv_obj_t* card);
// The Resväg hero row (UX review 2026-12-09): a value_body whose left column is centred on the body (max(the column,
// the block's 102)), so its lines sit as far from what is above as from what is below; the layout check measures the
// body as one box.
ValueCard hero_body(lv_obj_t* card);
// One row of the compact form inside a CardKind::compact card (a separator before every row but the first): L1 and L2
// at the left (add them to left), the compact value block in slot.
ValueCard compact_row(lv_obj_t* compact_card);

// The accent bar (GLOSSARY): a thin rounded bar in the card's inset at block's left, as tall as block, marking the
// best departure among its alternative rows: the accent colour, or orange for the replacement mark (A20, owner
// 2026-12-09). block is a box in a card (the bar is the card's child, in its inset).
enum class MarkKind { preferred, replacement };
lv_obj_t* accent_bar(lv_obj_t* block, MarkKind kind);
void update_accent_bar(lv_obj_t* bar, MarkKind kind);

// Lays the screen out until nothing moves: a wrapping row (a trip strip) learns its width only in the first pass, and
// the card around it its height in the next. Call before measuring.
void settle_layout(lv_obj_t* screen);
// obj's top, from the top of the scrolling list's visible area (a scrolled list: less its scroll). Lays the screen out
// first.
int32_t get_top_in(lv_obj_t* obj, lv_obj_t* list);

// ---- In-place updates (design "Screen updates") ----
// A screen keeps the objects that change from minute to minute as handles when it is built (the clock, a countdown,
// a time and its bar, the later line, a notice's words); its update function sets them through these, each changing
// only what differs (rendering.md: never set a text or style to the value it already has). Anything else that changes
// is a structural change: the screen is built again.

// A label made by text, paragraph or text_cut: its text and tone.
void update_text(lv_obj_t* label, std::string_view text, Tone tone);
// A text_line's parts. False, with nothing changed, when their roles differ (another count of parts in the line's own
// role is laid out in place).
bool update_text_line(lv_obj_t* line, std::span<const TextPart> parts);
// A block made by value_block in the same form: its word, value, unit and change, and their tones (a cell's text may
// come or go, and the value may turn into a word: the block's size never changes).
void update_value_block(lv_obj_t* block, const ValueBlock& value, BlockForm form);

// The screen one view function loaded last (a static of that function's file), forgotten when it is deleted: what its
// update function updates in place.
class ShownScreen {
 public:
  void load(lv_obj_t* screen);  // remembers the screen and loads it
  bool is_on_show() const;      // remembered, and the active screen

 private:
  lv_obj_t* screen_ = nullptr;
};

// The layout key the simulator records for obj (a card, the ring): "commute_card", "ring_notice_88" (layout_tags.h).
void set_layout_key(lv_obj_t* obj, std::string_view key);

}  // namespace ui_kit
