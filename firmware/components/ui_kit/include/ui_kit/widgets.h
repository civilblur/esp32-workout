#pragma once
// The UI kit's widgets: every part of a screen, built from tokens.h. The look is SIBYL: outlines and 1 px lines on the
// background, radius 0 (the switch and the slider too), no cards or shadows; pressed is accent_fill.
//
// Every text argument is a BilingualText already chosen for the language mode (to_bilingual); an empty secondary
// gives one line. The secondary line sits below the primary one in Role::label (I3). Role::label, button and title are
// shown upper case (ui_kit/text_case.h), so the user's own text (a network's name) goes only where the role is item or
// body. Callbacks are kept by the widget and freed with it; an empty callback means "not tappable". Everything a
// finger must hit is at least kMinTouchPx in both directions, except the keyboard's keys (see make_keyboard); a
// Size::control button (a stepper's - and +) is drawn 44 x 44 and takes touches over 48 x 48.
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
#include "ui_kit/vector_drawing.h"
#include "ui_kit/widget_specs.h"

namespace ui_kit {

// ---- Screens and text ----

// Set on a label (or a box of labels) that shows text that is not ours (a network's name): only such text may end in
// "…" when it is too long; interface text must fit (the simulator's text check fails it otherwise).
inline constexpr lv_obj_flag_t kSlTextFlag = LV_OBJ_FLAG_USER_1;
// Set by make_grouped_list on the list: the text check lines its rows' titles and values up.
inline constexpr lv_obj_flag_t kGroupedListFlag = LV_OBJ_FLAG_USER_2;
// A new screen (not loaded) filled with the background colour; it does not scroll.
lv_obj_t* make_screen();
// How many make_screen has made since the start (the simulator's in-place check: an update builds none).
uint32_t count_screens_made();

// A full-size column that scrolls vertically (a stack of Gap::between_cards): Inset::screen at the sides, under_bar
// above and below.
lv_obj_t* make_scroll_column(lv_obj_t* parent);

// A screen without a tab bar (setup): the status bar (no clock, no status word), the page header (make_nav_bar) and a
// scroll column filling the rest, Gap::under_header below the header. Nothing is pinned at the bottom but what the
// caller adds to the screen (the keyboard).
struct Page {
  lv_obj_t* screen;  // not loaded: lv_screen_load(page.screen)
  lv_obj_t* column;  // make_scroll_column
  lv_obj_t* header;  // make_nav_bar
};
Page make_page(const BilingualText& title, std::function<void()> on_back, const BilingualText& back_label);
// Marks the title of a make_nav_bar header as the user's own text (a network's name): it may end in "…".
void set_header_title_sl_text(lv_obj_t* header);
// The same for the back's words of a header without a title: cut where they would not fit the header.
void set_header_back_sl_text(lv_obj_t* header);

// Text that wraps over several lines: the primary language in role and tone, the secondary below it in Role::label.
// Full width; set a text_align style on it to centre the lines.
lv_obj_t* make_paragraph(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// Primary text in role and tone; the secondary below it in Role::label. Full width of the parent by default (set
// a flex grow or a width to change that); each line is one line and ends in "…" when too long. Set a text_align style
// on it to centre both lines.
lv_obj_t* make_bilingual_label(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// ---- Bars ----

// The page header: 56 px with a 1 px separator line under it (inside the 56). The title is shown as given (Role::item,
// one line, "…" when too long), so it may be a network's name (set_header_title_sl_text). With on_back and a title: a
// 48 x 48 back target (the chevron) at the left (padding 8) and the title from x 60. With on_back and no title: the
// chevron and back_label (Role::button) in one 48 px tall target. Without on_back the title starts at x 20.
// bar_size: Size::bar, or Size::session_bar for the session screen's 48 px one (the line inside it too).
lv_obj_t* make_nav_bar(lv_obj_t* parent, const BilingualText& title, std::function<void()> on_back,
                       const BilingualText& back_label = {}, Size bar_size = Size::bar);

// The tabs' status bar: 32 px tall with a 1 px separator line under it (inside the 32), Inset::screen at the sides, a
// row with the clock (child 0, Role::label in the label tone, empty while there is no clock) at the left and the status
// word (child 1, dim, empty unless set) at the right. The clock and the status word are children 0 and 1; the pill,
// when made (set_status_pill), child 2.
lv_obj_t* make_status_line(lv_obj_t* parent);
// Set the clock / the status word of a make_status_line bar. False when the bar is not one.
bool set_status_clock(lv_obj_t* status_line, std::string_view text);
bool set_status_word(lv_obj_t* status_line, std::string_view text);
// The session pill (GLOSSARY) in the middle of a make_status_line bar: an 8 px accent square and text (Role::label in
// the accent; the user's own words, cut when too long), tapped over 44 px tall. Made on the first call with a text;
// later calls set the words and on_tap in place; empty text hides it.
void set_status_pill(lv_obj_t* status_line, std::string_view text, std::function<void()> on_tap);
// One tab of the tab bar. icon may be nullptr: glyph then picks a Material Symbols icon (ui_kit/icons.h: home is
// kIconHome, routines kIconRoutines, stats kIconStats, music kIconMusic, settings kIconSettings; none: text only).
enum class TabGlyph { none, home, routines, stats, music, settings };
struct TabItem {
  BilingualText label;
  const lv_image_dsc_t* icon = nullptr;
  std::function<void()> on_tap;
  TabGlyph glyph = TabGlyph::none;
};

// The tab bar for the bottom of the screen (E4), Size::bar tall: equal-width tabs, the 20 px icon above the label
// (Role::label), centred. The selected tab is accent_text under a 2 px accent top edge, the others secondary_label
// under a 1 px separator one; a pressed tab is accent_fill. A TabItem with an empty on_tap is not clickable.
lv_obj_t* make_tab_bar(lv_obj_t* parent, std::span<const TabItem> items, int32_t selected);

// ---- Lists ----

// A section header above a grouped list: Role::label, from the rows' left edge.
lv_obj_t* make_section_header(lv_obj_t* parent, const BilingualText& text);

// A grouped list: rows as one ruled block, full width, a 1 px separator line under every row and over the first; no
// fill, no radius. Fill it with add_*_row.
lv_obj_t* make_grouped_list(lv_obj_t* parent);

// A row, Size::row tall (Size::row_two_line with two lines): the title at the left (Role::item), value (Role::body,
// secondary_label, may be empty) and a chevron at the right. Tappable (accent_fill while pressed) when on_tap is set.
lv_obj_t* add_list_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool has_chevron,
                       std::function<void()> on_tap);
// A row that takes no tap (false) or taps again (true); it looks the same either way.
void set_row_enabled(lv_obj_t* row, bool is_enabled);
// Replaces the right end of an add_list_row row (its value and chevron) with text in Role::body, dim; empty text
// brings the value and chevron back.
void set_row_trailing_text(lv_obj_t* row, std::string_view text);
// The list rows' disclosure chevron on its own, at the end of a line that opens more.
lv_obj_t* make_disclosure(lv_obj_t* parent);

// A row with a switch at the right (a 44 x 24 outline with a square knob: secondary label off, label on). Tapping
// anywhere on the row flips it and calls on_change with the new state.
lv_obj_t* add_switch_row(lv_obj_t* list, const BilingualText& title, bool is_on, std::function<void(bool)> on_change);

// Whether the switch of a row from add_switch_row is on.
bool is_switch_row_on(lv_obj_t* row);
// Lets a row from add_switch_row be tapped, or not: a row that can't has its switch dimmed and keeps its state.
void set_switch_row_enabled(lv_obj_t* row, bool is_enabled);

// One-of-several choice: a row with a check mark (accent_text) at the right when is_checked, value before it.
lv_obj_t* add_check_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool is_checked,
                        std::function<void()> on_tap);

// A row holding a slider over its full width (brightness: a 2 px track, filled in the label colour up to a 4 x 20 bar
// knob), the value min..max; on_change gets the new value, on_release the value the finger leaves it at (also when
// the press is lost). With low_icon and high_icon (ui_kit/icons.h), those icons sit at the slider's ends in
// secondary_label.
lv_obj_t* add_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max, std::function<void(int32_t)> on_change,
                         const char* low_icon = nullptr, const char* high_icon = nullptr,
                         std::function<void(int32_t)> on_release = {});

// A row, Size::row tall, whose title is a label over a value (LightFollow.dc.html's REFERENCE LIGHT): the label in
// Role::label, the value in Role::body (the user's own text, an entity's name: cut with "…" when too long), a chevron
// at the right. Tappable when on_tap is set.
lv_obj_t* add_labelled_row(lv_obj_t* list, std::string_view label, std::string_view value,
                           std::function<void()> on_tap);
// The value of a row from add_labelled_row, in place.
void set_labelled_row_value(lv_obj_t* row, std::string_view value);
// The state at the right of a row from add_labelled_row, before its chevron, in Role::body and tone (Tone::quiet: dim);
// empty hides it.
void set_labelled_row_state(lv_obj_t* row, std::string_view state, Tone tone = Tone::normal);

// Replaces the title of a row made by add_*_row with two lines in Role::body, the second in the secondary colour (a
// switch's name and when it applies: "Only at night"). The row stays Size::row tall.
void set_row_body_lines(lv_obj_t* row, std::string_view first, std::string_view second);

// One slider of add_slider_columns_row: its label over it, its value's words at its right.
struct SliderColumn {
  std::string label;
  int32_t value = 0;
  int32_t min = 0;
  int32_t max = 100;
  std::string value_text;  // "70 %"
  std::function<void(int32_t)> on_change = {};
  std::function<void(int32_t)> on_release = {};  // also when the press is lost, as add_slider_row's
};
// A row of labelled sliders side by side, Gap::columns apart, each as wide (LightFollow.dc.html: REFERENCE MAX alone,
// SCREEN FLOOR beside SCREEN CEILING): a column's label (Role::label) over its slider (add_slider_row's look) and the
// value's words (Role::body) right-aligned in a fixed slot at its right. 64 px tall.
lv_obj_t* add_slider_columns_row(lv_obj_t* list, std::span<const SliderColumn> columns);
// A column's value words and knob, in place; the knob is left alone while a finger holds that slider.
void set_slider_column(lv_obj_t* row, size_t index, int32_t value, std::string_view value_text);

// Puts an icon (ui_kit/icons.h) before the title of a row made by add_*_row, in a 32 px column (the icon centred),
// Gap::icon_text before the title: give every row of the list one, so the titles keep one left edge.
lv_obj_t* add_row_icon(lv_obj_t* row, const char* icon, Tone tone = Tone::accent);

// Marks the title of a row made by add_*_row as the user's own text (a network's
// name, as setup::parts::as_is): it may end in "…" when too long (kSlTextFlag).
void set_row_title_sl_text(lv_obj_t* row);

// A value at the right of a row made by add_list_row (with an empty value), built by the caller: an empty flex row
// (items centred, Gap::tight apart, at most half the row), before the chevron. Fill it with icon or text (Role::body
// for words and times, as add_list_row's value).
lv_obj_t* add_row_value(lv_obj_t* row);

// Replaces the title of a row made by add_*_row with mixed-tone lines (text_line): primary in Role::item, secondary
// (may be empty) below it in Role::label.
void set_row_title_parts(lv_obj_t* row, std::span<const TextPart> primary, std::span<const TextPart> secondary);

// Replaces the title of a row made by add_*_row with an empty column (it grows, as the title did) for the caller to
// fill. The row then takes the column's height plus 12 px above and below, at least Size::row.
lv_obj_t* replace_row_title(lv_obj_t* row);

// A row whose title column (replace_row_title) holds several lines: its icon (add_row_icon) beside the column's first
// line instead of centred on the row. Call after both are added.
void set_row_icon_beside_first_line(lv_obj_t* row);

// A plain-language line under a row's title saying what the option does for the person: Role::label (so upper case),
// wrapped, never cut. The row grows to fit it (at least Size::row_two_line, the title and description centred on the
// row). Primary language only. Empty: nothing.
void set_row_description(lv_obj_t* row, std::string_view description);

// A list footer below a grouped list: Role::label, wrapped, inset Inset::card at the sides.
lv_obj_t* make_section_footer(lv_obj_t* parent, const BilingualText& text);

// ---- Reorder by drag (GLOSSARY "Drag handle", DESIGN-LANGUAGE "Reorder by drag") ----

// Makes rows of one grouped list reorderable by a drag: rows are consecutive children of the list (all of them, or
// one group of them, as a variant's rows under its header), in their order. Each row gets the drag handle at its end
// (drag_indicator in secondary_label, right-aligned in a Size::touch wide target the row's height) and takes no tap;
// a single row gets an empty slot of the handle's width instead (is_reorderable), so its value keeps the others'
// edge. A press on the handle lifts the row at once, a long press anywhere on the row too; a plain swipe still
// scrolls the page. One drag at a time per list, whichever group (ReorderGuard).
// The lifted row (accent_fill, a 2 px accent outline on its edges over its contents, its handle in accent_text) is
// drawn over the others and follows the finger 1:1 within its rows; the others slide (ease out, kReorderSlideMs) to
// open the gap where it would land, an empty ruled row; near the page's top or bottom edge the page scrolls by itself,
// no further than its own rows' end (ui_kit/reorder_plan.h). On release it settles into the gap, then on_move(from,
// to) gets the move (none when it is back where it was). LV_EVENT_INDEV_RESET (lv_indev_reset) or PRESS_LOST cancels:
// the row slides back and nothing is reported. A screen change does not end the press (LVGL 9.2): the drop comes on
// release. The list deleted mid-drag ends it with nothing reported. Per frame only translate_y and the page's scroll
// move.
inline constexpr uint32_t kReorderSlideMs = 150;
void make_reorderable(std::span<lv_obj_t* const> rows, std::function<void(size_t from, size_t to)> on_move);

// ---- Controls ----

// Every button is a 1 px outline with Role::button words; pressed: accent_fill, except a filled button (already that
// colour), which turns into an accent ground with background-coloured words and icon.
enum class ButtonStyle {
  filled,       // the screen's one main action: accent outline, accent_fill, accent_text
  plain,        // a secondary action: separator outline, label-coloured words, no fill
  destructive,  // an action that deletes: warn outline and words, no fill
  quiet,        // a rare action that asks first: separator outline, dim words, no fill
};

// Takes a bar's item out of the line's flow and pins it in the middle of the bar or at its right end, so it stays put
// whatever the other items' widths.
enum class BarPlace { middle, end };
void place_in_bar(lv_obj_t* obj, BarPlace place);
// Takes obj out of its parent's flow and pins it across the bottom of the parent's content, over what is there, on the
// background colour (a warn line over a panel's last row, so the panel keeps its height).
void pin_to_bottom(lv_obj_t* obj);

// Turns a button grey and untappable (is_enabled false: off outline, secondary_label words, no fill, in every style),
// or back (true).
void set_button_enabled(lv_obj_t* button, bool is_enabled);

// A make_button button's words (one without an icon), changed in place; the button keeps its width.
void set_button_text(lv_obj_t* button, std::string_view words);

// A full-width button, 48 px tall. Set a width to make it narrower, or is_content_width: as wide as its words and
// Gap::columns beside them. icon (ui_kit/icons.h, may be nullptr): an icon before the words (Gap::icon_text), in their
// colour, centred with them.
lv_obj_t* make_button(lv_obj_t* parent, const BilingualText& text, ButtonStyle style, std::function<void()> on_tap,
                      const char* icon = nullptr, bool is_content_width = false);

// An editor page's "Unsaved changes" (dim) and SAVE (filled, as wide as its word), pinned at the right end of the
// page's header. It starts clean: no words and SAVE disabled, until update_save_group says there are changes.
lv_obj_t* make_save_group(lv_obj_t* header, std::string_view unsaved_words, std::string_view save_words,
                          std::function<void()> on_save);
void update_save_group(lv_obj_t* group, bool is_dirty);
// For a page whose changes may not be savable yet (a routine without an exercise): the words follow is_dirty, SAVE
// can_save.
void update_save_group(lv_obj_t* group, bool is_dirty, bool can_save);

// A segmented control: a 1 px outline, full width, one equal segment per item; the selected one is accent_fill with
// accent_text words, the others secondary_label. on_change gets the index of a newly selected segment. icons (may be
// empty, or one per item, nullptr for none): an icon before the item's words, centred with them. is_content_width:
// instead of the full width, each segment is as wide as its words (at least kMinTouchPx) and touched over 48 px tall,
// where its parent is that tall: the session bar's variants. is_compact (with is_content_width): 8 px beside the words
// instead of 12, so two controls share one row (STATS).
lv_obj_t* make_segmented(lv_obj_t* parent, std::span<const BilingualText> items, int32_t selected,
                         std::function<void(int32_t)> on_change, std::span<const char* const> icons = {},
                         bool is_content_width = false, bool is_compact = false);
// Disabled: the off outline, every segment's words secondary_label and no segment tappable; the picked one keeps its
// fill. Or back.
void set_segmented_enabled(lv_obj_t* segmented, bool is_enabled);
// Figures for words (Screen rotation's 0°, 90°): the segments' words without the button role's letter tracking, so a
// number reads as one, as a row's values do, and centred by their ink (a trailing ° has a wide right bearing; UX
// review 2026-12-28). Content-width segments narrow with them.
void set_segmented_figures(lv_obj_t* segmented);

// The wheels below: rows in the title font, the middle one (label colour, on an accent_fill band) selected, the others
// secondary_label.
// A wheel of whole minutes 0..max_minutes, showing numbers only (the screen labels the unit). Five rows tall.
// on_change gets the minutes each time the wheel settles on a new row.
lv_obj_t* make_minute_picker(lv_obj_t* parent, int32_t minutes, int32_t max_minutes,
                             std::function<void(int32_t)> on_change = {});
int32_t get_minute_picker_value(lv_obj_t* picker);

// 24-hour time wheels: hours 00–23 and minutes 00–59 (every minute a row, never rounded),
// visible_rows tall (odd; 3 where something must fit under them).
// on_change gets the minute of the day each time either wheel settles on a new row.
lv_obj_t* make_time_picker(lv_obj_t* parent, int32_t minute_of_day, uint32_t visible_rows = 5,
                           std::function<void(int32_t)> on_change = {});
int32_t get_time_picker_minute_of_day(lv_obj_t* picker);

// A wheel of given texts (e.g. dates), width_px wide (wider when a text needs it), five rows tall like the other
// pickers.
// on_change gets the selected index each time the wheel settles on a new row.
lv_obj_t* make_option_picker(lv_obj_t* parent, std::span<const std::string> options, int32_t selected,
                             int32_t width_px, std::function<void(int32_t)> on_change = {});

// One wheel of make_wheels: its texts and the selected one.
struct WheelColumn {
  std::span<const std::string> options;
  int32_t selected = 0;
};

// Wheels side by side behind one selection band (a date's day, month and year), each as wide as its widest text plus
// Inset::screen at each side, centred as a group; visible_rows tall (odd: the selection in the middle).
// on_change gets the index of a wheel the person turned.
lv_obj_t* make_wheels(lv_obj_t* parent, std::span<const WheelColumn> columns, uint32_t visible_rows = 5,
                      std::function<void(int32_t column)> on_change = {});
int32_t get_wheel_selected(lv_obj_t* wheels, int32_t column);
// Turns a wheel to selected (animated); on_change is not called.
void set_wheel_selected(lv_obj_t* wheels, int32_t column, int32_t selected);

// ---- Text entry ----

// A text field: a 1 px outline (separator; accent while focused), 48 px tall, the typed text on one line in
// Role::item, the placeholder in secondary_label while empty. With on_tap, the field is a button that opens the typing
// screen (its text area then takes no touches); without it, attach_keyboard to the field and its
// get_text_field_textarea.
lv_obj_t* make_text_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                          std::function<void()> on_tap = {});
lv_obj_t* get_text_field_textarea(lv_obj_t* field);

// Marks a text or password field refused (a wrong password): its outline is warn, focused or not; false puts the
// separator / accent outline back.
void set_field_error(lv_obj_t* field, bool has_error);

// A text field for a password, outlined as make_text_field's: the typed text as dots (as text when is_shown), no
// placeholder (the label above the field says what it is), and at the right end, inside the field, the words
// show_label / hide_label (text only, no outline) in a 48 px touch area that show or hide the text. Same height as the
// text field.
lv_obj_t* make_password_field(lv_obj_t* parent, std::string_view text,
                              const BilingualText& show_label, const BilingualText& hide_label, bool is_shown,
                              std::function<void(bool is_shown)> on_show = {});

// The password field's text area (as get_text_field_textarea).
lv_obj_t* get_password_field_textarea(lv_obj_t* field);

// The keyboard's return key (GLOSSARY "Return key"): the field's action, at the bottom right after the space bar, in
// the primary style (accent outline, accent_fill, accent_text). word: the action from the copy table, shown upper
// case. A tap hides the keyboard (not a pinned one), then calls on_return. is_ready: the key is enabled when this is
// empty or returns true for the text area's text (checked again after every change); disabled it is drawn with an
// off outline and dim word, and does nothing.
struct ReturnKey {
  std::string word;
  std::function<void()> on_return;
  std::function<bool(std::string_view text)> is_ready = {};
};

// The mockup keyboard, full width, at the bottom of the parent: 228 px tall, outlined keys 52 px tall with 4 px gaps
// and 8 px at the sides and below. The bottom row: the page key ("123", on a digits or symbols page "ABC"), the space
// bar, the return key. Word keys (123, #+=, ABC, the space word, the return key) are upper case in the button font;
// shift and delete are outline icons. The pages: keyboard_keys.h.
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

// Shows a page.
void set_keyboard_page(lv_obj_t* keyboard, KeyboardPage page);

// Connects the keyboard to a field (make_password_field, make_text_field) and its text area. While the keyboard shows,
// the text area is focused (its cursor blinks, on at once, also when empty); hidden, it is not, and the keyboard takes
// no room (a flex column's list gets the full height back). A tap on the field shows the keyboard; the return key, a
// tap anywhere outside the field and the keyboard, or a scroll of a hide_keyboard_on_scroll scroller hides it.
// is_shown: how it starts. on_shown gets each change made after that, so a screen built again keeps the user's choice:
// give it back as is_shown.
void attach_keyboard(lv_obj_t* keyboard, lv_obj_t* field, lv_obj_t* textarea, bool is_shown,
                     std::function<void(bool is_shown)> on_shown = {});
// A finger's scroll of scroller (the results, the page's column) hides the keyboard; a scroll from code does not.
void hide_keyboard_on_scroll(lv_obj_t* keyboard, lv_obj_t* scroller);
// Shows the keyboard for the screen's life with the text area focused: the return key, a tap outside and a scroll
// never hide it (no attach_keyboard / hide_keyboard_on_scroll for it).
void pin_keyboard(lv_obj_t* keyboard, lv_obj_t* textarea);
// false: no key responds and the return key is drawn disabled (a join being tried); true: normal again.
void set_keyboard_enabled(lv_obj_t* keyboard, bool is_enabled);
// Whether the return key responds now (the sim's check).
bool is_return_key_enabled(lv_obj_t* keyboard);
// Shows or hides the keyboard (and focuses or unfocuses its text area); on_shown gets a change.
void set_keyboard_shown(lv_obj_t* keyboard, bool is_shown);
bool is_keyboard_shown(lv_obj_t* keyboard);

// What open_text_entry_page asks for.
struct TextEntrySpec {
  std::string label;  // above the field
  std::string text;   // what the field starts with; the user's own, shown as given
  size_t max_bytes = 0;  // the return key's limit; ignored when max_chars is set
  bool allows_empty = false;  // the return key is ready for an empty text
  // Not 0: the keyboard types no more than this many characters (UTF-8 code points), the return key counts them, and a
  // quiet `{0}/{1}` count (char_count) under the field says how many are typed (GLOSSARY "Character count").
  size_t max_chars = 0;
  bool is_multi_line = false;  // three lines (Size::note_field)
  bool is_password = false;    // a password field (dots, SHOW / HIDE), never multi-line
  std::string return_word;
  std::function<void(std::string)> on_done;  // from the main loop's next pass, never inside the key's event
  std::function<void()> on_back;
};
// The page for typing a text (DESIGN-LANGUAGE "Edit"), loaded: ‹ BACK, the label, the field and the keyboard pinned at
// the bottom. The return key is enabled while the text is 1 to max_bytes bytes, or max_chars characters (from 0 with
// allows_empty). Returns the screen; its first child is the status bar.
lv_obj_t* open_text_entry_page(const TextEntrySpec& spec);

// ---- Code entry ----

// One box per digit (length even) in a full-width row, Size::code_box tall, Gap::in_line apart and twice that in the middle
// (Pairing.dc.html).
lv_obj_t* make_code_boxes(lv_obj_t* parent, const CodeBoxesSpec& spec);
// Shows spec in the boxes; their number stays the one they were made with.
void update_code_boxes(lv_obj_t* boxes, const CodeBoxesSpec& spec);

// The number pad (GLOSSARY): 1-9, then an empty cell, 0 and delete, in rows of 3 outlined keys Size::touch tall,
// Gap::in_line apart; full width.
lv_obj_t* make_number_pad(lv_obj_t* parent, std::function<void(char digit)> on_digit, std::function<void()> on_delete);
// false: every key is drawn off and dim and takes no tap; true: normal again. May be called from a key's own tap.
// An action key (add_number_pad_action) is left alone: set_button_enabled it.
void set_number_pad_enabled(lv_obj_t* pad, bool is_enabled);
// Puts a filled button with these words into the pad's empty cell, left of the 0 (VERIFY). Returns the button.
lv_obj_t* add_number_pad_action(lv_obj_t* pad, std::string_view words, std::function<void()> on_tap);

// One field for a code of any length (a two-factor code): Size::code_box tall, full width, the digits centred in
// Role::title, an accent outline (where the typing goes), warn when the code was refused.
lv_obj_t* make_code_field(lv_obj_t* parent);
void update_code_field(lv_obj_t* field, std::string_view digits, bool is_wrong);

// The centre of obj's digit key showing key ("0" to "9"); none when obj is no make_number_pad pad or has no such key.
// For the simulator's finger and the device's serial `type` (app::find_key_centre).
std::optional<lv_point_t> get_number_pad_key_centre(lv_obj_t* obj, std::string_view key);

// ---- Frames and layers (DESIGN-LANGUAGE "Close or back") ----

// A box with a 1 px separator outline whose top-right corner is cut at 45 degrees over 16 px (the corner filled with
// the background). A column (Gap::in_group) of its children inside a padding of 12 / 16; full width, as tall as them.
lv_obj_t* make_cut_frame(lv_obj_t* parent);

// A layer (GLOSSARY "Layer", a look or a quick choice) over the whole screen: a backdrop that eats taps, a cut frame
// 12 px from every edge, a 56 px header (title in Role::button, the close glyph in a 56 x 56 target) with a line under
// it, and body, a scroll column under that. The close glyph is the only way out: it closes the layer, then calls
// on_close.
struct Layer {
  lv_obj_t* root;
  lv_obj_t* body;
  std::shared_ptr<const bool> is_alive = {};  // false once the layer's object is deleted: close_layer's guard
  lv_obj_t* title = nullptr;  // the header's words
};
Layer open_layer(lv_obj_t* screen, std::string_view title, std::function<void()> on_close);
// A layer's title that holds the user's own text (an exercise's name): on up to two lines, then cut with "…"
// (kSlTextFlag), so the end of a long name still shows. It replaces the title open_layer made (layer.title follows).
void set_layer_title_two_lines(Layer& layer, std::string_view title);
// Closes a layer from code (a row picked in it, also from that row's own tap) without on_close; nothing when it is
// closed already (by its close glyph, or with its screen). The object goes on the next pass of the main loop.
void close_layer(Layer& layer);
// A layer's body as a scrolling part and a part that stays under it (Gap::in_group apart): for a body whose action must
// stay inside the layer however tall what is above it. The scroll column reaches the layer's right edge, so its bar
// stands in the inset; what is in either part keeps the body's inset.
struct LayerParts {
  lv_obj_t* scroll;
  lv_obj_t* foot;
};
LayerParts split_layer_body(const Layer& layer);

// A quick choice layer with a search (EntityPicker.dc.html): open_layer's frame and header, then, standing under the
// header, the search field (Inset 16 at the sides, 8 above and below), a part for segments, a separator line and a
// part for one pinned row; under them the rows' part, the only one that scrolls. The keyboard (make_keyboard's, the
// return key spec.return_word) docks across the screen's full width at its bottom; while it shows, the frame ends
// Gap::in_group above it. A tap on the field shows it; its return key, a tap outside the field and the keyboard, or a
// scroll of the rows hides it. The field: the typed text in Role::item, the placeholder dim while empty, and while it
// holds text spec.clear_words (Role::button, text only) at its right end, which empties it.
struct SearchLayerSpec {
  std::string title;
  // A line under the header, over the search field (Role::body, quiet, Inset 16 at the sides; NotifyPicker.dc.html):
  // what the choice is for. It stays while the rows scroll. Empty: none.
  std::string intro;
  std::string placeholder;
  std::string clear_words;
  std::string return_word;
  std::function<void(const std::string& text)> on_text_changed;  // a key or CLEAR changed the text
  std::function<void(bool is_shown)> on_keyboard_shown;
  std::function<void()> on_close;  // the close glyph (the layer is closed already)
};
struct SearchLayer {
  Layer layer;
  lv_obj_t* search = nullptr;    // the field's part: hide it for no search
  lv_obj_t* field = nullptr;
  lv_obj_t* keyboard = nullptr;
  lv_obj_t* segments = nullptr;  // for one make_segmented(…, is_content_width): wider than the frame, it scrolls
                                 // sideways, the last segment cut at the frame's edge; hide it while empty
  lv_obj_t* pinned = nullptr;    // for one make_grouped_list with one add_choice_row; hide it while empty
  lv_obj_t* rows = nullptr;      // for one make_grouped_list of add_choice_row rows, or a make_layer_notice
};
SearchLayer open_search_layer(lv_obj_t* screen, const SearchLayerSpec& spec);

// In place of a layer's rows: a line of text (Role::body, centred; Tone::quiet or warn) in the middle of parent and,
// with action words, a filled button as wide as them under it (Gap::between_cards).
lv_obj_t* make_layer_notice(lv_obj_t* parent, std::string_view text, Tone tone, std::string_view action = {},
                            std::function<void()> on_action = {});

// A dim line under a layer's rows (Role::body, quiet, centred), Inset 16 at the sides and Gap::under_header above and
// below: more rows than shown.
lv_obj_t* make_layer_footnote(lv_obj_t* parent, std::string_view text);

// A choice row of a layer's grouped list (EntityPicker.dc.html), Size::row tall: name (Role::item) over detail
// (Role::body, quiet; empty: one line), both the user's own text, cut with "…"; then value (Role::body, quiet; may be
// empty) and the check mark (accent_text) at the right. Selected: accent_fill, the name in accent_text, the check
// shown (else kept invisible, so the values line up).
// ChoiceMark::box (several of a list, DESIGN-LANGUAGE "Several of a list"): a checkbox at the right in place of the
// check (20 px square, a separator line; ticked: the accent line and the check in it). is_dim: the name and the box
// quiet (it takes no tick now); the row still taps.
enum class ChoiceMark { check, box };
lv_obj_t* add_choice_row(lv_obj_t* list, std::string_view name, std::string_view detail, std::string_view value,
                         bool is_selected, std::function<void()> on_tap, ChoiceMark mark = ChoiceMark::check,
                         bool is_dim = false);

// A link row of a page's grouped list (TriggerButtons.dc.html), Size::row tall: name (Role::item) over detail
// (Role::body, quiet; empty: one line), both the user's own text, cut with "…"; then tag (Role::label, quiet; may be
// empty) and the chevron at the right. is_dim: the name quiet too (the row still taps).
lv_obj_t* add_two_line_row(lv_obj_t* list, std::string_view name, std::string_view detail, std::string_view tag,
                           bool is_dim, std::function<void()> on_tap);

// ---- Trigger buttons (Music.dc.html's TRIGGERS, SessionSet.dc.html's WORKOUT MUSIC) ----

// How a trigger button looks: normal; held (a tap is being sent: accent_fill, it takes no tap); warn (the outline, the
// glyph and the words in warn: it failed); dim (secondary label: it can't work now, still tapped to say why).
enum class TriggerLook { normal, held, warn, dim };
struct TriggerButtonSpec {
  std::string words;  // the owner's own (upper-cased by the button role), cut with "…" when too long
  const char* glyph;  // ui_kit/icons.h
  TriggerLook look = TriggerLook::normal;
};
// A row of trigger buttons, Size::touch tall, Gap::in_group apart: two or fewer share its width; three or more are 168
// px each and the row scrolls sideways, the third cut with its glyph showing. Each: a 1 px separator outline, the 20 px
// glyph and its words Gap::tight apart, centred, 8 px at the sides.
lv_obj_t* make_trigger_row(lv_obj_t* parent);
// The row's buttons as given: made again when their number changed, else changed in place. on_tap gets a button's
// index; never called from a button's own tap with another number of buttons (it would delete it).
void update_trigger_row(lv_obj_t* row, std::span<const TriggerButtonSpec> buttons,
                        std::function<void(size_t index)> on_tap);
// One square trigger button, Size::touch, its glyph alone (the media bar's WORKOUT MUSIC); update_trigger_button sets
// its glyph and look.
lv_obj_t* make_trigger_button(lv_obj_t* parent, std::function<void()> on_tap);
void update_trigger_button(lv_obj_t* button, const char* glyph, TriggerLook look);

// A confirm box (GLOSSARY "Layer"): a small cut frame in the middle with text (Role::body), CANCEL and the named
// action side by side; no close glyph. Either button closes it, then calls its callback. detail (may be empty): a
// second paragraph under the text, dim, that says what the action stops.
void open_confirm(lv_obj_t* screen, std::string_view text, std::string_view action, ButtonStyle action_style,
                  std::function<void()> on_action, std::function<void()> on_cancel = {},
                  std::string_view detail = {});

// ---- Steppers and the split button ----

// - value unit +: two Size::control outlined buttons with the value between them (value_role, the unit in Role::body,
// quiet) in a Size::stepper_value column, Gap 8 apart (is_wide: stepper_value_wide, 4 apart); a value too long for
// the column and the space beside it takes a smaller role. A tap calls on_less or
// on_more once; a long press calls it at once and again every 150 ms. A button that can't is grey and takes no tap.
// The stepper is 48 tall with 2 px at its sides, around its buttons' touch areas: two steppers Gap::tight apart are
// the mockup's 52 px rows, and the drawn buttons end 2 px inside the stepper's edges.
struct StepperSpec {
  std::string value;
  std::string unit;
  bool can_less = true;
  bool can_more = true;
  std::function<void()> on_less;
  std::function<void()> on_more;
  bool is_wide = false;
  Role value_role = Role::title;
};
lv_obj_t* make_stepper(lv_obj_t* parent, const StepperSpec& spec);
void update_stepper(lv_obj_t* stepper, std::string_view value, bool can_less, bool can_more);

// ---- Toggles (GLOSSARY "Toggle") ----

// A wrap, full width, whose children are each 1/columns of its width, Gap::in_group apart.
lv_obj_t* make_toggle_grid(lv_obj_t* parent, int32_t columns);
// A toggle in a make_toggle_grid: 44 px tall, touched over 48, its words in the middle; on is accent_fill with an
// accent outline and accent_text words, off a separator outline and dim words. A tap flips it, then calls on_change.
lv_obj_t* add_toggle(lv_obj_t* grid, std::string_view text, bool is_on, std::function<void(bool)> on_change);
void set_toggle_on(lv_obj_t* toggle, bool is_on);

// The split button (GLOSSARY): a filled button Size::log_button tall, the main action's words and, after a divider, a
// chevron part (Size::split_chevron wide) that opens the menu of rarer actions.
lv_obj_t* make_split_button(lv_obj_t* parent, std::string_view text, std::function<void()> on_main,
                            std::function<void()> on_menu);
// is_enabled false: the whole button grey, neither part tappable. is_menu_open: the chevron points down.
void update_split_button(lv_obj_t* split_button, std::string_view text, bool is_enabled, bool is_menu_open);

// The split bar (GLOSSARY): full width, a 1 px separator line (child 0) over a Size::row_two_line row (child 1) of the
// parts. Its main part holds a column for the caller to fill (from the screen's margin), tapped as a whole when on_main
// is set; with on_more, a divider and a Size::split_chevron part with the expand_more glyph (a choice opens, as a
// picker's) follow it. Each part with a callback is accent_fill while pressed.
struct SplitBar {
  lv_obj_t* root;
  lv_obj_t* column;
};
SplitBar make_split_bar(lv_obj_t* parent, std::function<void()> on_main, std::function<void()> on_more);
// is_enabled false: the main part takes no tap (the caller dims its words); the chevron part stays as it is. Or back.
void set_split_bar_main_enabled(lv_obj_t* split_bar, bool is_enabled);

struct MenuItem {
  std::string text;    // Role::button
  std::string detail;  // at the right, Role::body, dim
  const char* icon = nullptr;
  bool is_enabled = true;
  std::function<void()> on_tap;
};
// A menu above anchor (8 px), as wide as it, Size::row rows in a separator outline; the page stays visible. A row's
// tap, a tap outside the menu and a tap on the anchor close it: on_closed, then the row's on_tap. An anchor deleted
// while its menu is open takes the menu with it, without on_closed. A shown `over` that the menu's top edge would cut
// is covered whole: the menu reaches up to its top, its foot staying 8 px above the anchor. While open the anchor has
// one more child (hidden, of no size), so it may be opened from the anchor's own tap.
void open_menu(lv_obj_t* anchor, std::span<const MenuItem> items, std::function<void()> on_closed,
               lv_obj_t* over = nullptr);

// A plain button as wide as its words, Size::control tall, touched over 48: one beside a figure (+1 MIN).
lv_obj_t* make_compact_button(lv_obj_t* parent, std::string_view words, std::function<void()> on_tap);
// A button that is only a glyph (ui_kit/icons.h), quiet, no outline: Size::control square, touched over 48.
lv_obj_t* make_glyph_button(lv_obj_t* parent, const char* glyph, std::function<void()> on_tap);
// A field's name beside a stepper (Role::label), 48 px tall, as wide as given; with on_tap it is a button, and glyph
// (may be nullptr) is a 16 px icon after the words, saying so. Without on_tap: plain words at the same place.
lv_obj_t* make_label_button(lv_obj_t* parent, std::string_view words, const char* glyph, std::function<void()> on_tap);
// A make_label_button's words wrap at their spaces where one line would pass width_px (the whole button, glyph
// included): the session's WEIGHT (KG) beside its stepper, on two lines (DESIGN-LANGUAGE "Web app", the board's
// weight label).
void fit_label_button(lv_obj_t* button, int32_t width_px);

// ---- The session screen's two panes ----

// A list Size::session_list wide with a 1 px line at its right, scrolling when its rows are taller than it, and beside
// it a column (a stack, Gap::paragraph) for the form. Fills its parent.
struct SidePanes {
  lv_obj_t* root;
  lv_obj_t* list;
  lv_obj_t* main;
};
SidePanes make_side_panes(lv_obj_t* parent);
// A row of the list, height_px tall: a flex row (items centred, 8 apart) for the caller to fill. Pressed:
// accent_fill.
lv_obj_t* add_side_row(lv_obj_t* list, int32_t height_px, std::function<void()> on_tap);
// Selected: accent_fill and a 2 px accent mark at the left.
void set_side_row_selected(lv_obj_t* row, bool is_selected);

// ---- Heat map and progress ----

// The heat map (DESIGN-LANGUAGE "Heat map"): 10 px squares 4 px apart, 24 px between months, the row labels at the
// left, the month labels above; an accent line 4 px under a fulfilled week. As large as its spec, or with
// spec.max_width the newest weeks that fit it (a first month left narrower than its name is left out whole).
lv_obj_t* make_heat_map(lv_obj_t* parent, const HeatMapSpec& spec);
// Where each month shown starts (its first square and its label), from the map's left edge, as make_heat_map draws spec
// (its weeks fitted to max_width first): another column can line up with one.
std::vector<int32_t> get_heat_map_month_lefts(const HeatMapSpec& spec);

// One mark per tone in a row: 14 x 3 px, 3 apart; large: 20 x 4, 4 apart. done: the text colour; next: accent;
// open: off.
lv_obj_t* make_progress_marks(lv_obj_t* parent, std::span<const MarkTone> tones, bool is_large);
void update_progress_marks(lv_obj_t* marks, std::span<const MarkTone> tones);

// A 3 px full-width track (off) filled from the left (accent) to permille of it.
lv_obj_t* make_progress_line(lv_obj_t* parent);
void set_progress_line(lv_obj_t* progress_line, int32_t permille);

// A spinner (GLOSSARY): a fixed 2 px accent arc turning at one steady rate. Both sizes are 16 px now.
enum class SpinnerSize { small, large };
lv_obj_t* make_spinner(lv_obj_t* parent, SpinnerSize spinner_size);

// The Wi-Fi list's row end, drawn: a padlock (secondary_label) when the network has a password, and the signal fan (a
// dot and two arcs; bars of the 3 parts in the label colour, the rest in off).
void add_wifi_row_icons(lv_obj_t* row, bool is_locked, int32_t bars);

// ---- STATS ----

// The point chart (GLOSSARY "Point chart", Stats.dc.html): the y words in a column at the left with a grid line each, a
// line through the points, an 8 px circle per point (filled when marked) with its label above it, and the x words at
// the bottom. Days place the points, so a gap in time shows. A word that would run into one already placed is left
// out (marked points' labels go first). Full width; the caller sets the height (a flex grow).
lv_obj_t* make_point_chart(lv_obj_t* parent, const PointChartSpec& spec);
// Each point's circle on the screen, in the spec's order, once the chart is laid out (the simulator's checks).
std::vector<lv_area_t> get_point_chart_points(lv_obj_t* chart);

// The light follow chart (FollowChartSpec, ui_kit/widget_specs.h), kFollowChartWidthPx x kFollowChartHeightPx: the
// axes in the off colour, the reference max's upright dashed, the line in the label colour, the dot in the accent with
// dashed guides to the axes, the words in Role::label. A word that would run into another is left out.
lv_obj_t* make_follow_chart(lv_obj_t* parent, const FollowChartSpec& spec);
void update_follow_chart(lv_obj_t* chart, const FollowChartSpec& spec);  // in place
// The point's dot on the screen, once laid out (the simulator's checks); none without one.
std::optional<lv_area_t> get_follow_chart_dot(lv_obj_t* chart);

// A 16 px arrow pointing right ("gives": the light follow readout), drawn in the secondary label colour, centred in a
// box the beside role's line box tall.
lv_obj_t* make_arrow(lv_obj_t* parent, Role beside);

// The group bar (GLOSSARY "Group bar"): 10 px, the main part then the helping one, the average a 2 x 16 dim mark.
// Full width of what the caller gives it, 16 px tall.
lv_obj_t* make_group_bar(lv_obj_t* parent, const GroupBarSpec& spec);

enum class LegendMark { open_point, marked_point, main_part, helping_part };
struct LegendItem {
  LegendMark mark;
  std::string words;  // Role::label
};
// The marks of a point chart or a group bar, each with what it means, in one line.
lv_obj_t* make_legend(lv_obj_t* parent, std::span<const LegendItem> items);

// A name that opens a choice (Stats.dc.html): the user's own text (Role::item, at most two lines, then "…") with a down
// chevron right after it. It takes the room left in parent, a flex row, so add its other items first (then move it to
// the front); at least Size::touch tall, accent_fill while pressed.
lv_obj_t* make_picker(lv_obj_t* parent, std::string_view name, std::function<void()> on_tap);

// ---- Drawings ----

// A vector drawing (the exercise pictures, the muscle map), size_px tall and view_width / view_units as wide, in the
// palette of the time it is made; it takes no touches. The drawing's spans must outlive the object.
lv_obj_t* make_vector_drawing(lv_obj_t* parent, const VectorDrawing& drawing, int32_t size_px);

// Redraws obj's area now and returns how long it took, in ms of LVGL's tick (rendering and flush; for timing on the
// board: the simulator's headless tick does not move while it draws). Call it with the LVGL lock held.
uint32_t measure_redraw_ms(lv_obj_t* obj);

// ---- Media controls (DESIGN-LANGUAGE "Media controls") ----

// Play / pause: a disc (accent_fill, an accent outline) with the play_arrow or pause icon, and round it the track
// position, lit from 12 o'clock clockwise. is_large: MUSIC's, 104 px, in a ring of 60 ticks; else the media bar's,
// 40 px (touched over 48), in a plain 2 px ring. The caller adds the tap (LV_EVENT_CLICKED) when it makes it.
// It starts disabled: update_play_ring gives it its state (the icon is pause while playing). Disabled: all in off,
// untappable.
lv_obj_t* make_play_ring(lv_obj_t* parent, bool is_large);
void update_play_ring(lv_obj_t* ring, int32_t position_permille, bool is_playing, bool is_enabled);

// The previous / next track's glyph, a button: is_large 64 x 64 with a 24 px glyph (MUSIC), else 40 x 48, touched
// over 48 (the media bar). A button that can't is in off and takes no tap (set_skip_button_enabled).
lv_obj_t* make_skip_button(lv_obj_t* parent, bool is_next, bool is_large, std::function<void()> on_tap);
void set_skip_button_enabled(lv_obj_t* button, bool is_enabled);

// MUSIC's status line mark: four 3 px bars, 6 12 9 14 high in the accent while playing, else 3 high and dim.
lv_obj_t* make_level_bars(lv_obj_t* parent);
void update_level_bars(lv_obj_t* bars, bool is_playing);

// The volume buttons (GLOSSARY "Volume buttons", Music.dc.html): − and + (a stepper's, without its repeat: one call a
// tap), between them the level as 10 segments 12 px high, 4 px apart (lit in the text colour, or the secondary one
// with is_dim; the rest outlined in off) and the value's words ("45 %", Muted, –), right-aligned in 56 px. Full width,
// 48 px tall. update_volume_steps: lit 0..10; can_step false: both buttons off and untappable.
lv_obj_t* make_volume_steps(lv_obj_t* parent, std::function<void()> on_down, std::function<void()> on_up);
void update_volume_steps(lv_obj_t* steps, int32_t lit, bool is_dim, std::string_view value, Tone value_tone,
                         bool can_step);

// ---- The dumbbell and how-to layers' parts ----

// A box with a 1 px outline around its content (a column, as large as it): separator, or warn for Tone::warn.
// is_padded: 8 px above and below, 12 px at the sides.
lv_obj_t* make_outline_box(lv_obj_t* parent, Tone tone, bool is_padded);
// The long arrow between two readouts, 24 x 48.
lv_obj_t* make_flow_arrow(lv_obj_t* parent);
// One dumbbell from the side (Dumbbell.dc.html), 405 x 116: the handle, and each side's plates as boxes, higher and
// wider the heavier, with their weights under them. A missing plate is dashed in warn. A side too long for the sleeve
// is drawn narrower, with fewer weights named. Under the grip, the handle bracket and spec.handle_label (a bare handle
// too); it stands still while the plates move.
lv_obj_t* make_dumbbell_drawing(lv_obj_t* parent, const DumbbellSpec& spec);
// Shows spec on a make_dumbbell_drawing: the plates move to it (ui_kit/dumbbell_motion.h: off at the sleeve's end, then
// on, 300 ms, ease-out), only the drawing redrawn each frame. A new spec while they move starts from what is shown; the
// same load again changes nothing.
void update_dumbbell_drawing(lv_obj_t* drawing, const DumbbellSpec& spec);
// Whether its plates still move.
bool is_dumbbell_drawing_moving(lv_obj_t* drawing);
// How many plates of a side its load writes the weight under (the simulator's check).
int32_t count_dumbbell_named_plates(lv_obj_t* drawing);

}  // namespace ui_kit
