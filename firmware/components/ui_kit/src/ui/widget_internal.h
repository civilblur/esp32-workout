#pragma once
// Helpers shared by the UI kit's widgets; not part of the kit's interface.
#include <functional>
#include <string>
#include <string_view>

#include "lvgl.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/roles.h"
#include "ui_kit/tokens.h"

namespace ui_kit::internal {

inline constexpr lv_opa_t kSecondaryOnColorOpa = LV_OPA_70;  // a secondary line on a coloured background

// An object with no theme style: transparent, not clickable, not scrollable, sized to its content.
lv_obj_t* make_box(lv_obj_t* parent);

// The text cursor's width; a field's text area is padded by it at the left, so the cursor at the start of the text
// (an empty field) is drawn inside the text area and not cut off.
inline constexpr int32_t kCursorPx = kSpace2;

// The one-line text area of a text, search or password field, flex-grown in the field's row: Role::item text, the
// cursor a kCursorPx accent bar that blinks while the text area is focused (LV_STATE_FOCUSED). Focus is the
// keyboard's to give (attach_keyboard), never a tap's: LVGL's own click focus is off.
lv_obj_t* make_field_textarea(lv_obj_t* field, std::string_view text);

// The outline of a text or password field (48 px tall, padding 0 12, a 1 px outline: accent while the text area is
// focused, separator otherwise, warn after set_field_error). Call it on the field once its text area exists.
void style_field(lv_obj_t* field, lv_obj_t* textarea);

// Calls handler for every event of code on obj; the handler is freed when obj is deleted.
void on_event(lv_obj_t* obj, lv_event_code_t code, std::function<void(lv_event_t*)> handler);

// Makes obj clickable and calls on_tap when it is clicked. Does nothing when on_tap is empty.
void set_on_tap(lv_obj_t* obj, std::function<void()> on_tap);

// The font and the letter spacing (px) of a role: what a text in the role is drawn with.
// The text a role shows: upper case for label, button and title, as given otherwise.
std::string shown_text(Role role, std::string_view text);
const lv_font_t* get_role_font(Role role);
int32_t get_role_letter_space(Role role);

// A label of one line in role and tone, cut as text_cut cuts (the one "…") when it does not fit its width (width
// 100 % of the parent). Not kSlTextFlag: the simulator's text check fails copy text it cuts.
lv_obj_t* make_line_label(lv_obj_t* parent, std::string_view text, Role role, Tone tone = Tone::normal);

// Makes label a cut label (text_cut's cut): LV_LABEL_LONG_CLIP, its text kept whole and shown on one line, fitted to
// the label's width on each size change (ui_kit/text_fit.h).
void attach_cut(lv_obj_t* label);
// Undoes attach_cut: the label shows its whole text (on one line) and is never cut (a label sized to its text).
void remove_cut(lv_obj_t* label);
// A cut label's whole text (it shows that text fitted), or nullptr for any other label.
std::string* get_cut_text(lv_obj_t* label);
// Sets a cut label's whole text (whole: get_cut_text's) and shows it fitted to the label's width.
void set_cut_text(lv_obj_t* label, std::string* whole, std::string_view text);

// An icon in a font of its own size (the tab bar's 20 px icons): a label box_px square.
lv_obj_t* make_sized_icon(lv_obj_t* parent, const char* glyph, const lv_font_t* font, int32_t box_px, lv_color_t color);

// A layer's body: a grouped list that starts it stands flush under the header, whose line is the list's top line, and
// spans the frame, its rows inset inside (RoutineEditAdd.dc.html).
inline constexpr lv_obj_flag_t kLayerBodyFlag = LV_OBJ_FLAG_USER_3;

// An icon of the 20 px icon font (font_icon_tab) in a 20 px box, the font's line, so it shares its centre with what
// stands beside it.
inline constexpr int32_t kMediumIconPx = 20;
lv_obj_t* make_medium_icon(lv_obj_t* parent, const char* glyph, lv_color_t color);

// Recolours a make_bilingual_label: the primary line, and the secondary line (with its opacity). Tones: the colour of
// the label's role in that tone.
void set_bilingual_colors(lv_obj_t* text, lv_color_t primary, lv_color_t secondary,
                          lv_opa_t secondary_opa = LV_OPA_COVER);
void set_bilingual_tones(lv_obj_t* text, Tone primary, Tone secondary, lv_opa_t secondary_opa = LV_OPA_COVER);

// Sizes a make_bilingual_label (and its lines) to its text instead of the parent's width; never cut (remove_cut).
void fit_bilingual_to_text(lv_obj_t* text);

// The outline chevron glyph (kIconChevronLeft back, kIconChevronRight disclosure), a px square: font_icon_tab from
// 20 px, font_icon_small below.
lv_obj_t* make_chevron(lv_obj_t* parent, bool points_left, int32_t px, lv_color_t color);

// set_on_tap for a control that can be disabled: nothing happens when it was disabled under the finger (LVGL still
// sends CLICKED on the release).
void set_on_enabled_tap(lv_obj_t* obj, std::function<void()> on_tap);

// Calls on_change(true) when a finger goes down on obj and on_change(false) when it lifts or leaves: for the children's
// colours, which don't follow their parent's pressed state.
void on_pressed_change(lv_obj_t* obj, std::function<void(bool is_pressed)> on_change);

// Hides a make_cover box now and deletes it on the main loop's next pass, so it may be called from its own tap or
// one of its children's; nothing more happens if it is deleted first. Only for make_cover's: they watch for that
// from the start, as no callback may be added to an object while it handles an event (LVGL 9.2.2 lv_event_send holds
// on to the list, which moves when it grows).
void delete_later(lv_obj_t* cover);

// A full-screen box floating over the screen that takes every tap, so nothing under it gets one.
lv_obj_t* make_cover(lv_obj_t* screen);

}  // namespace ui_kit::internal
