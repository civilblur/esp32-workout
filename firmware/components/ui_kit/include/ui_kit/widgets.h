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

// Set on a label (or a box of labels) that shows text that is not ours (a network's name): only such text may end in
// "…" when it is too long; interface text must fit (the simulator's text check fails it otherwise).
inline constexpr lv_obj_flag_t kSlTextFlag = LV_OBJ_FLAG_USER_1;
// Set by make_grouped_list on the list: the text check lines its rows' titles and values up.
inline constexpr lv_obj_flag_t kGroupedListFlag = LV_OBJ_FLAG_USER_2;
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
struct Page {
  lv_obj_t* screen;  // not loaded: lv_screen_load(page.screen)
  lv_obj_t* column;  // make_scroll_column
  lv_obj_t* footer;  // nullptr without a footer
};
Page make_page(const BilingualText& title, std::function<void()> on_back, const BilingualText& back_label,
               bool has_footer);

// Text that wraps over several lines: the primary language in role, the secondary below it in caption, both in tone.
// Full width; set a text_align style on it to centre the lines.
lv_obj_t* make_paragraph(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// Primary text in role; the secondary below it in caption, secondary colour. Full width of the parent by default (set
// a flex grow or a width to change that); each line is one line and ends in "…" when too long. Set a text_align style
// on it to centre both lines.
lv_obj_t* make_bilingual_label(lv_obj_t* parent, const BilingualText& text, Role role, Tone tone = Tone::normal);

// ---- Bars ----

// The page header: 56 px with a 1 px separator line under it. With on_back: a 48 x 48 back target (the chevron) at the
// left (padding 8) and the title (Role::item, one line, "…" when too long) from x 60. Without a title, the back is the
// chevron and back_label (Role::button) in one 48 px tall button. Without on_back the title starts at x 20.
lv_obj_t* make_nav_bar(lv_obj_t* parent, const BilingualText& title, std::function<void()> on_back,
                       const BilingualText& back_label = {});

// The tabs' status bar: 32 px tall with a 1 px separator line under it (inside the 32), Inset::screen at the sides, a
// row with the clock (child 0, Role::label in the label tone, empty while there is no clock) at the left and the status
// word (child 1, dim, empty unless set) at the right; always these two children.
lv_obj_t* make_status_line(lv_obj_t* parent);
// Set the clock / the status word of a make_status_line bar. False when the bar is not one.
bool set_status_clock(lv_obj_t* status_line, std::string_view text);
bool set_status_word(lv_obj_t* status_line, std::string_view text);
// One tab of the tab bar. icon may be nullptr: glyph then picks a Material Symbols icon (ui_kit/icons.h: home is
// kIconHome, routines kIconRoutines, stats kIconStats, music kIconMusic, settings kIconSettings; none: text only).
enum class TabGlyph { none, home, routines, stats, music, settings };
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
// A row that takes no tap (false) or taps again (true); it looks the same either way.
void set_row_enabled(lv_obj_t* row, bool is_enabled);
// Replaces the right end of an add_list_row row (its value and chevron) with text in Role::body, dim; empty text
// brings the value and chevron back.
void set_row_trailing_text(lv_obj_t* row, std::string_view text);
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

// Puts an icon (ui_kit/icons.h) before the title of a row made by add_*_row, iOS Settings style, in a 32 px column
// (the icon centred), Gap::icon_text before the title: give every row of the list one, so the titles keep one left
// edge; the separators then start at the title.
lv_obj_t* add_row_icon(lv_obj_t* row, const char* icon, Tone tone = Tone::accent);

// Marks the title of a row made by add_*_row as the user's own text (a network's
// name, as setup::parts::as_is): it may end in "…" when too long (kSlTextFlag).
void set_row_title_sl_text(lv_obj_t* row);

// A value at the right of a row made by add_list_row (with an empty value), built by the caller: an empty flex row
// (items centred, Gap::tight apart, at most half the row), before the chevron. Fill it with icon, make_line_badge or
// text (Role::body for words and times, as add_list_row's value).
lv_obj_t* add_row_value(lv_obj_t* row);

// Replaces the title of a row made by add_*_row with mixed-colour lines (make_text_line), e.g. "Byt till ● 4 vid
// Gullmarsplan": primary in Role::item, secondary (may be empty) below it in Role::label.
void set_row_title_parts(lv_obj_t* row, std::span<const TextPart> primary, std::span<const TextPart> secondary);

// Replaces the title of a row made by add_*_row with an empty column (it grows, as the title did) for the caller to
// fill: e.g. a trip strip over a commute's name, or "› ● 4 Gullmarsplan". The row then takes the column's height plus
// 12 px above and below, at least Size::row.
lv_obj_t* replace_row_title(lv_obj_t* row);

// A row whose title column (replace_row_title) holds several lines: its icon (add_row_icon) beside the column's first
// line instead of centred on the row (a stop's row, as tall as its lines' badges need). Call after both are added.
void set_row_icon_beside_first_line(lv_obj_t* row);

// A plain-language line under a row's title saying what the option does for the person ("Skärmen blir mörkare när
// ingen rör den"): Role::label, wrapped, never cut. The row grows to fit it (at least Size::row_two_line, the title
// and description centred on the row). Primary language only. Empty: nothing.
void set_row_description(lv_obj_t* row, std::string_view description);

// iOS list footer below a grouped list: caption text in kColorSecondaryLabel, wrapped, inset like the rows.
lv_obj_t* make_section_footer(lv_obj_t* parent, const BilingualText& text);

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

// ---- Text entry ----

// iOS text field: the typed text on one line in Role::item, the placeholder (both lines) while empty, on
// kColorGroupedBackground. Size::touch tall, taller when the placeholder has two lines. With on_tap, the field is a
// button that opens the typing screen (its text area then takes no touches); without it, attach_keyboard to the field
// and its get_text_field_textarea.
lv_obj_t* make_text_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                          std::function<void()> on_tap = {});
lv_obj_t* get_text_field_textarea(lv_obj_t* field);

// Marks a text or password field refused (a wrong password): its outline is warn, focused or not; false puts the
// separator / accent outline back.
void set_field_error(lv_obj_t* field, bool has_error);

// A text field for a password: the typed text as dots (as text when is_shown), no placeholder (the label above the field
// says what it is), and at the right end, inside the field, the words show_label / hide_label (text only, no outline) in
// a 48 px touch area that show or hide the text. Same height as the text field.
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

// Connects the keyboard to a field (make_password_field, make_text_field) and its text area, iOS's
// way. While the keyboard shows, the text area is focused (its cursor blinks, on at once, also when empty); hidden,
// it is not, and the keyboard takes no room (a flex column's list gets the full height back). A tap on the field shows
// the keyboard; the return key, a tap anywhere outside the field and the keyboard, or a scroll of a
// hide_keyboard_on_scroll scroller hides it. is_shown: how it starts. on_shown gets each change made after that, so a
// screen built again keeps the user's choice: give it back as is_shown.
void attach_keyboard(lv_obj_t* keyboard, lv_obj_t* field, lv_obj_t* textarea, bool is_shown,
                     std::function<void(bool is_shown)> on_shown = {});
// A scroll of scroller (the results, the page's column) hides the keyboard.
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

// A spinner (GLOSSARY): a fixed arc turning at one steady rate; small beside a header, large on its own.
enum class SpinnerSize { small, large };
lv_obj_t* make_spinner(lv_obj_t* parent, SpinnerSize spinner_size);

// The Wi-Fi list's row end, as iOS draws it: a padlock when the network has a password, and the signal fan (bars of
// 3 lit, the rest dimmed).
void add_wifi_row_icons(lv_obj_t* row, bool is_locked, int32_t bars);

}  // namespace ui_kit
