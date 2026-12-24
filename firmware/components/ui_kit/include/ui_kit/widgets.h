#pragma once
// The UI kit's widgets: every part of a screen, built from tokens.h, looking and behaving like iOS in dark mode.
//
// Every text argument is a BilingualText already chosen for the language mode (to_bilingual); an empty secondary
// gives one line. The secondary line sits below the primary one, one font step smaller, in kColorSecondaryLabel
// (REQUIREMENTS I3). Callbacks are kept by the widget and freed with it; an empty callback means "not tappable".
// Everything a finger must hit is at least kMinTouchPx in both directions, except the keyboard's keys (see
// make_keyboard).
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "lvgl.h"
#include "ui_kit/bilingual_text.h"
#include "ui_kit/keyboard_keys.h"  // KeyboardMode, KeyboardPage
#include "ui_kit/roles.h"
#include "ui_kit/tokens.h"

namespace ui_kit {

// ---- Screens and text ----

// Set on a label (or a box of labels) that shows SL text (stop, line, direction names, SL notices): only SL text may
// end in "…" when it is too long; interface text must fit (the simulator's text check fails it otherwise).
inline constexpr lv_obj_flag_t kSlTextFlag = LV_OBJ_FLAG_USER_1;
// Set by make_grouped_list on the list: the text check lines its rows' titles and values up.
inline constexpr lv_obj_flag_t kGroupedListFlag = LV_OBJ_FLAG_USER_2;
// Set on a row of columns that must start at one top edge (a card's left column and its countdown): the text check
// fails it when the tops of what its children show differ by more than 1 px (instead of lining up centres).
inline constexpr lv_obj_flag_t kTopAlignedFlag = LV_OBJ_FLAG_USER_3;
// Set on a countdown's fixed-width slot (GLOSSARY "Countdown slot"): the text check fails it when a text inside it
// (the digits, the unit or state word) is not centred on the slot within 1 px.
inline constexpr lv_obj_flag_t kCountdownSlotFlag = LV_OBJ_FLAG_USER_4;

// A new black screen (not loaded) that does not scroll.
lv_obj_t* make_screen();
// How many make_screen has made since the start (the simulator's in-place check: an update builds none).
uint32_t count_screens_made();

// A full-size column that scrolls vertically (a stack of Gap::between_cards): Inset::screen at the sides, under_bar
// above and below.
lv_obj_t* make_scroll_column(lv_obj_t* parent);

// A screen without a tab bar (setup, settings): the nav bar at the top, a scroll column filling the middle and, when
// has_footer, a footer at the bottom for the screen's one main button (make_button into it), which never scrolls away.
// While the column has more below its bottom edge (a list longer than the screen), a hairline tops the footer, as
// iOS's toolbar edge: the list visibly goes on under it and stops above the button when scrolled to its end.
// title_icon (ui_kit/icons.h, may be nullptr): an icon before the nav bar's title.
struct Page {
  lv_obj_t* screen;  // not loaded: lv_screen_load(page.screen)
  lv_obj_t* column;  // make_scroll_column
  lv_obj_t* footer;  // nullptr without a footer
};
Page make_page(const BilingualText& title, std::function<void()> on_back, const BilingualText& back_label,
               bool has_footer, const char* title_icon = nullptr);

// Text that wraps over several lines: the primary language in role, the secondary below it in caption, both in tone.
// Full width; set a text_align style on it to centre the lines.
lv_obj_t* make_paragraph(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// Primary text in role; the secondary below it in caption, secondary colour. Full width of the parent by default (set
// a flex grow or a width to change that); each line is one line and ends in "…" when too long. Set a text_align style
// on it to centre both lines.
lv_obj_t* make_bilingual_label(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// "● 17": a filled dot in the line colour, Gap::tight, then the line number in role and tone (REQUIREMENTS A11).
lv_obj_t* make_line_badge(lv_obj_t* parent, lv_color_t line_color, std::string_view number, Role role = Role::body,
                          Tone tone = Tone::normal);

// ---- Line chips (GLOSSARY "Line chip"; spec 2026-12-10-resvag-routes-design.md section 5) ----

// A ride's mark: its vehicle (the metro's T mark, else its plain glyph) and its line chip. The chip's colour is the
// vehicle type's (app::get_chip_color), never the line badge's.
struct RideMark {
  bool is_metro = false;         // the T mark
  const char* glyph = nullptr;   // any other mode: its vehicle's glyph (ui_kit/icons.h), unframed, the label tone
  lv_color_t chip_color{};
  std::string number;            // the line's number (SL text)
};

// A line chip: the line's number in white bold trip_strip on its colour, corners Size::line_chip_radius, Gap::tight
// inside each side, at least as wide as tall.
// tone: normal, or old_data for a greyed old-data card (the chip, the T mark and the glyphs grey; 11b, M2).
lv_obj_t* make_line_chip(lv_obj_t* parent, lv_color_t color, std::string_view number, Tone tone = Tone::normal);
// The metro's mark (the tunnelbana sign): a bold "T" cut out of a small rounded box in the text colour, Size::icon
// square; its letter in the colour behind it (the card's, the list's, the screen's).
lv_obj_t* make_t_mark(lv_obj_t* parent, Tone tone = Tone::normal);
// The vehicle mark and the chip, Size::line_chip_icon_gap apart, ink to ink.
lv_obj_t* make_ride_mark(lv_obj_t* parent, const RideMark& mark, Tone tone = Tone::normal);
// The trip arrow (GLOSSARY "Trip arrow"): a dotted line and a two-stroke head, drawn (not a glyph), Size::icon wide,
// the quiet line box tall, the quiet text colour (old_data: grey). The card's L2, between boarding and arrival.
lv_obj_t* make_trip_arrow(lv_obj_t* parent, Tone tone = Tone::normal);
// An icon trimmed to its ink (owner 2026-12-10: square icon boxes made narrow icons look further from their
// neighbours): the label as wide as the glyph's drawn box, its text moved left by its side bearing; the icon box tall.
lv_obj_t* make_inked_icon(lv_obj_t* parent, const char* glyph, Role role, Tone tone);
// A row whose items are gap apart, measured ink to ink (its icons made by make_inked_icon, its chips filled boxes):
// not a Gap role, so the layout check's shared gaps (which measure boxes) leave it out.
lv_obj_t* make_ink_line(lv_obj_t* parent, Size gap);
// The route as line chips (the Resväg card's L3, the route list's rows): each ride's mark, "›" between rides
// (Size::route_chevron_gap from its neighbours), the walking figure last when has_walk_out (the card and the big
// countdown; none for a 0 min walk, none on the route list: owner 2026-12-13).
// stops (none of today's callers): per ride, words quiet after its chip (the stop it is boarded at), empty for none; cut
// with "…" when a ride would not fit a line. Full width of parent; wraps onto more lines, Gap::in_line apart, only
// between rides: a ride and the "›" after it are one item, the walking figure part of the last ride's, so it never
// stands alone. Returns the wrap.
lv_obj_t* make_route_chips(lv_obj_t* parent, std::span<const RideMark> rides, bool has_walk_out,
                           std::span<const std::string> stops = {}, Tone tone = Tone::normal);
// Whether a make_route_chips wrap takes more than one line: its last item starts below the first's bottom.
bool is_wrapped(lv_obj_t* wrap);

// ---- Bars ----

// iOS navigation bar: the title centred (Role::title), with title_icon (ui_kit/icons.h) before it when
// set; a back button at the left (chevron, plus back_label when it is not empty: pass to_bilingual(CopyId::back,
// mode)) when on_back is set. Size::bar tall, Size::row_two_line when the title or the back label has two lines.
lv_obj_t* make_nav_bar(lv_obj_t* parent, const BilingualText& title, std::function<void()> on_back,
                       const BilingualText& back_label = {}, const char* title_icon = nullptr);

// The nav bar's back button on its own, in a row's flow (chevron and back_label, Size::touch tall): setup's search
// steps, whose top row is the search field, keep "‹ Tillbaka" at the top left without a nav bar's height.
lv_obj_t* make_back_link(lv_obj_t* parent, const BilingualText& label, std::function<void()> on_back);

// The tabs' status bar's line: Size::status_bar tall with the under_bar gap to the content as its own bottom padding,
// Inset::screen at the sides, a flex row (make_frame's status bar; owner 2026-12-09: the screens that keep it).
lv_obj_t* make_status_line(lv_obj_t* parent);
// The clock in a status line, in the status bar's place and role: the middle, out of the line's flow.
lv_obj_t* add_status_clock(lv_obj_t* status_line, std::string_view clock_text);
// The top bar of a screen that keeps the tabs' status bar in place (the big countdown and its warnings view, owner
// 2026-12-09): "‹ Tillbaka" at the left (back_label: to_bilingual(CopyId::back, mode)), the clock in the middle, where
// the tabs show it. clock: the clock's line, set it in place with update_text_line; nullptr with no clock_text.
struct ClockBar {
  lv_obj_t* bar = nullptr;
  lv_obj_t* clock = nullptr;
};
ClockBar make_clock_bar(lv_obj_t* parent, std::string_view clock_text, const BilingualText& back_label,
                        std::function<void()> on_back);

// One tab of the tab bar. icon may be nullptr: glyph then picks a Material Symbols icon (ui_kit/icons.h: train is
// kIconTrainFront, the unframed train front, the commute tab (owner 2026-12-10); clock is kIconClock, the Tidtabell
// tab; gear is settings; none: text only).
enum class TabGlyph { none, train, clock, gear };
struct TabItem {
  BilingualText label;
  const lv_image_dsc_t* icon = nullptr;
  std::function<void()> on_tap;
  TabGlyph glyph = TabGlyph::none;
};

// iOS tab bar for the bottom of the screen (REQUIREMENTS E4), Size::bar tall: equal-width tabs, the icon (26) above
// the label (caption), centred,
// the selected tab in kColorAccent, the others in kColorSecondaryLabel, a hairline on top.
// A TabItem with an empty on_tap is not clickable.
lv_obj_t* make_tab_bar(lv_obj_t* parent, std::span<const TabItem> items, int32_t selected);

// ---- Lists ----

// A section header above a grouped list: caption text in kColorSecondaryLabel, inset like the rows.
lv_obj_t* make_section_header(lv_obj_t* parent, const BilingualText& text);

// iOS inset grouped list: rounded kColorGroupedBackground, full width; fill it with add_*_row.
lv_obj_t* make_grouped_list(lv_obj_t* parent);

// A row: the title at the left, value (kColorSecondaryLabel, may be empty) and a chevron at the right. Tappable
// (darkens while pressed) when on_tap is set. Rows after the first get an inset separator line.
lv_obj_t* add_list_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool has_chevron,
                       std::function<void()> on_tap);
// The list rows' disclosure chevron on its own, at the end of a line that opens more (the weather card's warning).
lv_obj_t* make_disclosure(lv_obj_t* parent);

// A row with an iOS switch at the right. Tapping anywhere on the row flips it and calls on_change with the new state.
lv_obj_t* add_switch_row(lv_obj_t* list, const BilingualText& title, bool is_on, std::function<void(bool)> on_change);

// Whether the switch of a row from add_switch_row is on.
bool is_switch_row_on(lv_obj_t* row);
// Lets a row from add_switch_row be tapped, or not: a row that can't is dimmed (iOS's disabled switch) and keeps its
// state (a favourite's last line on).
void set_switch_row_enabled(lv_obj_t* row, bool is_enabled);

// iOS one-of-several choice: a row with a checkmark (kColorAccent) at the right when is_checked, value before it.
lv_obj_t* add_check_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool is_checked,
                        std::function<void()> on_tap);

// iOS multi-select: a row with a circle before its title, empty (secondary colour) until ticked, then filled with a
// check (kColorAccent). Any number of rows may be ticked; on_tap flips it (the caller builds the list again).
lv_obj_t* add_select_row(lv_obj_t* list, const BilingualText& title, bool is_selected, std::function<void()> on_tap);
// Lets a row from add_select_row be tapped, or not: a row that can't has its circle dimmed, as a disabled switch, its
// title kept at full ink (a route past the card limit is still read).
void set_select_row_enabled(lv_obj_t* row, bool is_enabled);

// A row holding a slider over its full width (brightness), the value min..max; on_change gets the new value. With
// low_icon and high_icon (ui_kit/icons.h), those icons sit at the slider's ends in kColorSecondaryLabel, as iOS's
// brightness slider has them instead of a header.
lv_obj_t* add_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max, std::function<void(int32_t)> on_change,
                         const char* low_icon = nullptr, const char* high_icon = nullptr,
                         std::function<void(int32_t)> on_release = {});

// The colour a slider's end dot shows.
enum class SliderEnd { warm, cool, tint_green, tint_magenta };

// A slider row (as add_slider_row) with a small colour dot at each end, no words: the dot at the left is low_end's, the
// one at the right high_end's. The track has no fill (a fill from the left would read as "more of the left colour").
// mark_value: a notch at that value, above and below the track (the recommended value of warmth and tint); nullopt:
// none. on_release gets the value the finger leaves the slider at, once (the one write to the store, as
// add_slider_row's). is_inert: dimmed and no touch (the colour temperature while Night Shift is Av).
lv_obj_t* add_colour_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                                std::function<void(int32_t)> on_change, SliderEnd low_end, SliderEnd high_end,
                                std::optional<int32_t> mark_value, std::function<void(int32_t)> on_release = {},
                                bool is_inert = false);

// Puts the line's chip (make_line_chip) before the title of a row made by add_*_row (picking a favourite's lines: the
// group's icon names the vehicle type).
void add_row_line_chip(lv_obj_t* row, lv_color_t chip_color, std::string_view number);

// Puts an icon (ui_kit/icons.h) before the title of a row made by add_*_row, iOS Settings style, in a 32 px column
// (the icon centred), Gap::icon_text before the title: give every row of the list one, so the titles keep one left
// edge; the separators then start at the title.
lv_obj_t* add_row_icon(lv_obj_t* row, const char* icon, Tone tone = Tone::accent);

// Marks the title of a row made by add_*_row as SL text or the user's own text (a stop's, a network's or a birthday's
// name, as setup::parts::as_is): it may end in "…" when too long (kSlTextFlag).
void set_row_title_sl_text(lv_obj_t* row);

// A value at the right of a row made by add_list_row (with an empty value), built by the caller: an empty flex row
// (items centred, Gap::tight apart, at most half the row), before the chevron. Fill it with icon, make_line_badge or
// text (Role::quiet for words and times, as add_list_row's value).
lv_obj_t* add_row_value(lv_obj_t* row);

// Replaces the title of a row made by add_*_row with mixed-colour lines (make_text_line), e.g. "Byt till ● 4 vid
// Gullmarsplan": primary in Role::body, secondary (may be empty) below it in Role::caption.
void set_row_title_parts(lv_obj_t* row, std::span<const TextPart> primary, std::span<const TextPart> secondary);

// Replaces the title of a row made by add_*_row with an empty column (it grows, as the title did) for the caller to
// fill: e.g. a trip strip over a commute's name, or "› ● 4 Gullmarsplan". The row then takes the column's height plus
// 12 px above and below, at least Size::row.
lv_obj_t* replace_row_title(lv_obj_t* row);

// A row whose title column (replace_row_title) holds several lines: its icon (add_row_icon) beside the column's first
// line instead of centred on the row (a stop's row, as tall as its lines' badges need). Call after both are added.
void set_row_icon_beside_first_line(lv_obj_t* row);

// A plain-language line under a row's title saying what the option does for the person ("Skärmen blir mörkare när
// ingen rör den"): Role::caption, wrapped, never cut. The row grows to fit it (at least Size::row_two_line, the title
// and description centred on the row). Primary language only. Empty: nothing.
void set_row_description(lv_obj_t* row, std::string_view description);

// iOS list footer below a grouped list: caption text in kColorSecondaryLabel, wrapped, inset like the rows.
lv_obj_t* make_section_footer(lv_obj_t* parent, const BilingualText& text);

// ---- Reorderable lists (owner bug report 2026-12-13: reordering as iOS does it, not "visually binary") ----

// A row a drag lifted is not tapped: each row's tap callback asks is_tap_taken() first (make it before the rows, hand it
// to make_reorderable after).
struct ReorderTaps {
  bool is_lifted_since_press = false;
  // True once: the release of a lifted row (its click that follows is not a tap).
  bool is_tap_taken() {
    const bool is_taken = is_lifted_since_press;
    is_lifted_since_press = false;
    return is_taken;
  }
};
// Makes a grouped list's rows reorderable (Resvägar's commutes, a commute's routes). Each row gets the drag handle at
// its right edge: three short lines in the chevron colour in a Size::touch wide touch area. A press on the handle lifts
// the row at once, a long press anywhere on the row too (the page stops scrolling). The lifted row rises (about 1.03×,
// raised background and shadow, kReorderLiftMs) above the others and follows the finger 1:1; the others slide (ease
// out, kReorderSlideMs) to open the gap where it would land (ui_kit/reorder_plan.h). On release it settles into that
// slot, then on_move(from, to) gets the move (none when it is back where it was). The finger lost, or lifted outside
// the list, cancels: the row slides back and nothing is saved. Per frame only translate_y moves.
inline constexpr uint32_t kReorderLiftMs = 150;
inline constexpr uint32_t kReorderSlideMs = 180;
void make_reorderable(lv_obj_t* list, std::shared_ptr<ReorderTaps> taps,
                      std::function<void(size_t from, size_t to)> on_move);

// ---- Controls ----

enum class ButtonStyle {
  filled,       // the screen's one main action: white on kColorAccent
  plain,        // a secondary action: kColorAccent text, no background
  destructive,  // an action that deletes: kColorRed text on kColorGroupedBackground
};

// A plain button for a bar (the status bar's "Redigera", GLOSSARY "Edit button"): its words in the accent colour,
// Size::status_bar tall, as wide as the words with Gap::in_line at each side; its touch area reaches Size::touch below
// it, so its parent must reach that far (the status bar holds the under_bar gap).
lv_obj_t* make_bar_button(lv_obj_t* parent, std::string_view text, std::function<void()> on_tap);
// Takes a bar's item out of the line's flow and pins it, as the nav bar's title and back button: in the middle of the
// bar (the status bar's clock) or at its end (the edit button); either stays put whatever the other items' widths.
enum class BarPlace { middle, end };
void place_in_bar(lv_obj_t* obj, BarPlace place);

// Turns a plain button without an icon grey and untappable (is_enabled false), or back (true): "Använd rekommenderad"
// while the sliders already stand at the recommended values. A filled button without an icon keeps a grey fill
// (kColorFill) with tertiary words while disabled: setup's "Fortsätt" on the line choice while no line is on.
void set_button_enabled(lv_obj_t* button, bool is_enabled);

// A full-width button, Size::row tall (Size::row_two_line with two lines). Set a width to make it narrower.
// icon (ui_kit/icons.h, may be nullptr): an icon before the words (Gap::icon_text), in their colour, centred with them
// (kIconAdd on the "Lägg till …" buttons).
lv_obj_t* make_button(lv_obj_t* parent, const BilingualText& text, ButtonStyle style, std::function<void()> on_tap,
                      const char* icon = nullptr);

// iOS segmented control: full width, one equal segment per item, the selected one raised. on_change gets the index
// of a newly selected segment. icons (may be empty, or one per item, nullptr for none): an icon before
// the item's words, centred with them.
lv_obj_t* make_segmented(lv_obj_t* parent, std::span<const BilingualText> items, int32_t selected,
                         std::function<void(int32_t)> on_change, std::span<const char* const> icons = {});

// iOS wheel of whole minutes 0..max_minutes, showing numbers only (the screen labels the unit). Five rows tall.
// on_change gets the minutes each time the wheel settles on a new row.
lv_obj_t* make_minute_picker(lv_obj_t* parent, int32_t minutes, int32_t max_minutes,
                             std::function<void(int32_t)> on_change = {});
int32_t get_minute_picker_value(lv_obj_t* picker);

// iOS 24-hour time wheels: hours 00–23 and minutes 00–59 (every minute a row, never rounded),
// visible_rows tall (odd; 3 where something must fit under them).
// on_change gets the minute of the day each time either wheel settles on a new row.
lv_obj_t* make_time_picker(lv_obj_t* parent, int32_t minute_of_day, uint32_t visible_rows = 5,
                           std::function<void(int32_t)> on_change = {});
int32_t get_time_picker_minute_of_day(lv_obj_t* picker);

// iOS wheel of given texts (e.g. dates), width_px wide (wider when a text needs it), five rows tall like the other
// pickers.
// on_change gets the selected index each time the wheel settles on a new row.
lv_obj_t* make_option_picker(lv_obj_t* parent, std::span<const std::string> options, int32_t selected,
                             int32_t width_px, std::function<void(int32_t)> on_change = {});

// One wheel of make_wheels: its texts and the selected one.
struct WheelColumn {
  std::span<const std::string> options;
  int32_t selected = 0;
};

// iOS date-style wheels side by side behind one selection band (a birthday's day, month and year), each as wide as
// its widest text, centred as a group; visible_rows tall (odd: the selection in the middle).
// on_change gets the index of a wheel the person turned.
lv_obj_t* make_wheels(lv_obj_t* parent, std::span<const WheelColumn> columns, uint32_t visible_rows = 5,
                      std::function<void(int32_t column)> on_change = {});
int32_t get_wheel_selected(lv_obj_t* wheels, int32_t column);
// Turns a wheel to selected (animated, as iOS moves a day wheel off 31 April); on_change is not called.
void set_wheel_selected(lv_obj_t* wheels, int32_t column, int32_t selected);

// iOS filter chip: an icon (ui_kit/icons.h) before its word (Role::caption, Gap::icon_text), in a rounded box
// Size::touch tall and as wide as they are; on: kColorAccent with icon and word in white, off: kColorFill with them in
// kColorLabel. A tap flips it and calls on_change. Several chips go in a ui_kit::wrap(parent, Gap::in_line).
lv_obj_t* make_chip(lv_obj_t* parent, const char* icon, std::string_view word, bool is_on,
                    std::function<void(bool)> on_change);

// ---- Text entry ----

// iOS text field: the typed text on one line in Role::body, the placeholder (both lines) while empty, on
// kColorGroupedBackground. Size::touch tall, taller when the placeholder has two lines. With on_tap, the field is a
// button that opens the typing screen (its text area then takes no touches); without it, attach_keyboard to the field
// and its get_text_field_textarea.
lv_obj_t* make_text_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                          std::function<void()> on_tap = {});
lv_obj_t* get_text_field_textarea(lv_obj_t* field);

// iOS search field: magnifier, the typed text, a clear button while there is text; the placeholder (both lines) while
// empty. Size::touch tall, taller when the placeholder has two lines.
// on_clear is called after the clear button has emptied the text.
lv_obj_t* make_search_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                            std::function<void()> on_clear = {});

// The search field's text area: attach_keyboard to it (which focuses it: the cursor), or read its text. Also the
// place field's (make_place_field).
lv_obj_t* get_search_field_textarea(lv_obj_t* field);

// The place search's field (GLOSSARY "Place search"; Apple Maps' directions): the search field with its label ("Från",
// "Till") at its left inside it, in the quiet body tone, where the magnifier would be, kept while typing; the typed
// text after it; the hint ("Adress, plats eller hållplats") after the label while empty. Size::touch tall, taller
// when the label or the hint has two lines. on_clear is called after the clear button has emptied the text.
lv_obj_t* make_place_field(lv_obj_t* parent, const BilingualText& label, std::string_view text,
                           const BilingualText& hint, std::function<void()> on_clear = {});

// iOS text field for a password: the typed text as dots (as text when is_shown), the placeholder while empty, and at
// the right a plain button with show_label ("Visa") that shows or hides the text. Same height as the search field.
lv_obj_t* make_password_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                              const BilingualText& show_label, const BilingualText& hide_label, bool is_shown,
                              std::function<void(bool is_shown)> on_show = {});

// The password field's text area (as get_search_field_textarea).
lv_obj_t* get_password_field_textarea(lv_obj_t* field);

// The keyboard's return key (GLOSSARY "Return key"): the field's action, at iOS's place (the bottom right, after the
// space bar), in kColorAccent with a white word one size smaller than the letters. word: the action in the primary
// language, from the copy table ("Sök", "Anslut", "Klar"). A tap hides the keyboard, then calls on_return.
struct ReturnKey {
  std::string word;
  std::function<void()> on_return;
  bool needs_text = false;  // dimmed and inert while the text area is empty ("Anslut" with no password)
};

// iOS-style Swedish keyboard, full width, at the bottom of the parent. Keys are 50 px tall; 11 letter columns on
// 480 px leave each key about 40 px wide, below kMinTouchPx (as on any phone keyboard). The bottom row: the page key
// ("123", on a digits or symbols page "ABC"), the space bar in the middle, the return key. Word keys (123, #+=, ABC,
// the return key) are drawn one size smaller than the letters, in font_body. The pages: keyboard_keys.h.
// on_text_changed gets the text area's whole text after each key that changed it; on_page_changed the page after each
// change of page (shift, 123, #+=, ABC).
lv_obj_t* make_keyboard(lv_obj_t* parent, KeyboardMode mode, ReturnKey return_key,
                        std::function<void(const std::string& text)> on_text_changed = {},
                        std::function<void(KeyboardPage)> on_page_changed = {});

// The centre of the key with this text on a make_keyboard keyboard's page now showing; none when obj is no such
// keyboard or has no such visible key. For the simulator's finger and the device's serial tap-text.
std::optional<lv_point_t> get_keyboard_key_centre(lv_obj_t* obj, std::string_view key);

// The text area the keyboard types into (nullptr: none), without attach_keyboard's showing and hiding.
void set_keyboard_textarea(lv_obj_t* keyboard, lv_obj_t* textarea);

// Shows a page (the search keyboard shows upper as lower: to_shown_page).
void set_keyboard_page(lv_obj_t* keyboard, KeyboardPage page);

// Connects the keyboard to a field (make_search_field, make_password_field, make_text_field) and its text area, iOS's
// way. While the keyboard shows, the text area is focused (its cursor blinks, on at once, also when empty); hidden,
// it is not, and the keyboard takes no room (a flex column's list gets the full height back). A tap on the field shows
// the keyboard; the return key, a tap anywhere outside the field and the keyboard, or a scroll of a
// hide_keyboard_on_scroll scroller hides it. is_shown: how it starts. on_shown gets each change made after that, so a
// screen built again (a search's answer) keeps the user's choice: give it back as is_shown.
void attach_keyboard(lv_obj_t* keyboard, lv_obj_t* field, lv_obj_t* textarea, bool is_shown,
                     std::function<void(bool is_shown)> on_shown = {});
// A scroll of scroller (the results, the page's column) hides the keyboard.
void hide_keyboard_on_scroll(lv_obj_t* keyboard, lv_obj_t* scroller);
// Shows or hides the keyboard (and focuses or unfocuses its text area); on_shown gets a change.
void set_keyboard_shown(lv_obj_t* keyboard, bool is_shown);
bool is_keyboard_shown(lv_obj_t* keyboard);

// ---- Notices ----

enum class NoticeKind { info, warning, problem };

// The notice card (spec "Notice card", 448 × 88 with two lines): the cause's icon (24, Inset::card in, centred on line
// 1), Gap::icon_text, then line 1 (Role::body: "Inget Wi-Fi", or "● 17" and SL's header) and line 2 (Role::caption,
// Gap::paragraph under it: "Uppdaterad 07:27 · Tiderna kan ha ändrats", or SL's full text in at most two lines).
// icon is the cause's icon (ui_kit/icons.h: kIconWarning an SL disruption, kIconWifiOff, kIconCloudOff, kIconClock,
// kIconEventBusy), drawn grey (warning, problem: grey means old data, red is kept for a past leave time) or accent
// (info).
struct NoticeContent {
  NoticeKind kind = NoticeKind::info;
  const char* icon = nullptr;
  BilingualText text;           // line 1
  BilingualText detail;         // line 2, interface text; may be empty
  std::string sl_text;          // line 2 when there is no detail: SL's own text, untranslated, at most two lines
  bool has_line = false;        // draw "● <line_number>" in line_color before line 1
  lv_color_t line_color{};
  std::string line_number;
  // The line as its ride mark (the vehicle mark and the line chip) in place of the "●" badge: the big countdown's
  // warning row (spec §8).
  std::optional<RideMark> line_mark;
  bool is_sl_text = false;      // line 1 is SL text (SL's header): it may end in "…"
  bool is_wifi_animated = false;  // the animated Wi-Fi icon in place of icon (the Wi-Fi retry, GLOSSARY)
  // The icon's colour in place of the kind's (SMHI's warning levels: Tone::warning, warning_orange, warning_red).
  std::optional<Tone> icon_tone;
  bool shows_all_sl_text = false;  // SL's header and text wrap and are never cut (make_notice_sheet)
  // The big countdown (owner 2026-12-05): SL's header (at most 2 lines) and text share max_lines lines (3), the last
  // shown ending in "…"; when anything is cut, details_label ("Visa detaljer") as a plain text button under the lines,
  // and a tap on it or the card calls on_details (open make_notice_sheet). 0: no cap.
  int32_t max_lines = 0;
  BilingualText details_label;
  std::function<void()> on_details;
  // The notice sheet only: the text in titled parts (SMHI's "Händelsebeskrivning", "Vad ska jag tänka på?"), after
  // sl_text, each title a heading over its text.
  struct Section {
    std::string title;
    std::string text;
  };
  std::vector<Section> sections;
};
lv_obj_t* make_notice(lv_obj_t* parent, const NoticeContent& content);
// The same icon and lines as the first row of an existing card, without a card of their own (the compact form
// offline: the notice and the commutes share one card so three commutes fit; spec "Order and fit").
void make_notice_row(lv_obj_t* card, const NoticeContent& content);

// The big countdown's warning row (owner 2026-12-09; it was a two-row panel, 2026-12-07): one row, Size::touch tall, at
// the screen's bottom, no card around it: the first item's icon, line badge and header (SL text, cut with "…"), then at
// the right details_label ("Visa detaljer"), or more_label ("Visa 1 till") when there are more items (get_warning_panel_plan). A tap on the
// button or the row calls on_details (the sheet with every whole text).
struct WarningPanelContent {
  std::vector<NoticeContent> items;  // in order of importance; each with its header in text and its full text in sl_text
  BilingualText details_label;
  BilingualText more_label;  // used when get_warning_panel_plan(...).counts; the caller words it with its hidden
  // The big countdown's trip state (Resväg spec §8; "Försenad 4 min"), in body red in the first item's place; every
  // item is then behind the button, the warning icon alone for any count. Empty: none.
  std::string state_text;
  std::function<void()> on_details;
};
lv_obj_t* make_warning_panel(lv_obj_t* parent, const WarningPanelContent& content);
// The warnings view (GLOSSARY "Notice sheet"): every notice's whole text over the screen, the rest dimmed, under the
// screen's own top bar in its place (make_clock_bar: "‹ Tillbaka" closes it, the clock at the centre). Larger and
// clearer (owner 2026-12-13, readable from about 1 m): the header in heading, the text in reading (normal colour, a
// 1.5 line), a section's title in title with Gap::between_cards above it. A tap outside
// the sheet closes it too (it deletes itself, then on_close). layer: the dimmed layer (full screen, floating); clock:
// the bar's clock line, to set in place while it shows (nullptr without a clock; gone with the layer).
struct SheetBar {
  std::string clock_text;
  BilingualText back_label;
};
struct NoticeSheet {
  lv_obj_t* layer = nullptr;
  lv_obj_t* clock = nullptr;
};
NoticeSheet make_notice_sheet(lv_obj_t* screen, std::span<const NoticeContent> contents, const SheetBar& top,
                              std::function<void()> on_close = {});

// ---- Glance parts ----


// The time left, iOS-timer style: percent (0..100) of a ring size_px across with a Size::ring_stroke stroke, or of a
// bar Size::time_bar tall that fills its width (at least Size::touch), in color on the fill colour's track.
lv_obj_t* make_time_ring(lv_obj_t* parent, int32_t percent, lv_color_t color, int32_t size_px);
// The big countdown's ring block (Resväg spec §8; owner 2026-12-11: "13, 1 and 3, then 1 looks misaligned"), once laid
// out: each label (one line each, top to bottom) centred across the ring on its drawn ink ("Gå" leaning left by
// Size::ring_word_lean), then column (the ring's child holding them) moved down so the labels' ink, the top of the
// first to the bottom of the last, sits on the ring's middle (down, a line's ink is its letters' body: from the cap
// line, not å's ring; get_line_ink); a top line too wide for the clearance rule (Size::ring_stroke and Gap::columns inside the ring) moves
// it further down (get_ring_block_shift). Translations only, reset first: call it again after a text changes.
void centre_ring_block(lv_obj_t* ring, lv_obj_t* column, std::span<lv_obj_t* const> labels);
// The wrap of a route's steps (make_route_chips' and the big countdown's timeline): its parent's width, its items
// Size::route_chevron_gap apart across (measured ink to ink by their make_ink_line items), Gap::in_line between lines.
lv_obj_t* make_route_wrap(lv_obj_t* parent);
lv_obj_t* make_time_bar(lv_obj_t* parent, int32_t percent, lv_color_t color);
// A ring or bar made above, set to percent and color (only what differs; roles.h "In-place updates").
void update_time_ring(lv_obj_t* ring, int32_t percent, lv_color_t color);
void update_time_bar(lv_obj_t* bar, int32_t percent, lv_color_t color);

// A spinner (GLOSSARY): a fixed arc turning at one steady rate; small beside a header, large on its own, value in a
// Resväg card's value block (the height of its countdown number, orchestrator 2026-12-13).
enum class SpinnerSize { small, value, large };
lv_obj_t* make_spinner(lv_obj_t* parent, SpinnerSize spinner_size);

// A QR code holding `data` (the phone setup page's address): black modules on a white rounded card with its quiet zone,
// in both appearances (a phone camera reads dark on light), 232 px square. nullptr when the data does not fit a QR code.
lv_obj_t* make_qr_code(lv_obj_t* parent, std::string_view data);

// The Wi-Fi list's row end, as iOS draws it: a padlock when the network has a password, and the signal fan (bars of
// 3 lit, the rest dimmed).
void add_wifi_row_icons(lv_obj_t* row, bool is_locked, int32_t bars);

// The animated Wi-Fi icon (GLOSSARY): the Wi-Fi list's fan (a dot and two arcs), drawn in a glyph icon's box
// (Size::icon), lighting one part after another, then over again, every 500 ms from the tick count (as the spinner
// turns: one built again carries on). Lit in the tone's colour (Tone::quiet: the notice's grey), the rest the lit colour
// at half over the background. One lv_timer; it redraws only when a part lights, never while animations are paused.
lv_obj_t* make_animated_wifi(lv_obj_t* parent, Tone tone = Tone::quiet);
// Pauses the animated Wi-Fi icons' redraws (the app: while the backlight is off, nothing is redrawn for no one).
void set_animations_paused(bool is_paused);
// "Joining Wi-Fi by itself" as one quiet line: the animated Wi-Fi icon, Gap::icon_text, words in Role::quiet ("Ansluter
// till Wi-Fi…"): the start-up screen's slow Wi-Fi line and the tabs' Wi-Fi wait.
lv_obj_t* make_joining_wifi_line(lv_obj_t* parent, std::string_view words);

// The logo (GLOSSARY "Logo"), drawn in code: a thick ring open at the top right, like the big countdown's ring with
// time running, and a dot at its centre, in the label colour; size_px square (Size::logo on the start-up screen).
lv_obj_t* make_logo(lv_obj_t* parent, int32_t size_px);

// ---- Alerts ----

// One button of an alert, top to bottom. filled is drawn bold (iOS's preferred action), destructive red, plain blue.
struct AlertButton {
  BilingualText text;
  ButtonStyle style = ButtonStyle::plain;
  std::function<void()> on_tap;
};

// iOS alert over the screen: the screen dimmed, a centred rounded box with the title (Role::title), the message
// (wrapped, centred) and the buttons stacked below hairlines. Returns the dimming layer (delete it to close).
lv_obj_t* make_alert(lv_obj_t* screen, const BilingualText& title, const BilingualText& message,
                     std::span<const AlertButton> buttons);

}  // namespace ui_kit
