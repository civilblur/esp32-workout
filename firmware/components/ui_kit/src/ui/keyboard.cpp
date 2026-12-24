// make_keyboard: iOS-style Swedish keyboard on a button matrix, with its own key handling; attach_keyboard: the field
// it types into, and when it shows (GLOSSARY "Return key").
//
// The pages' keys and which page a key opens are pure text (ui_kit/keyboard_keys.h); here each key gets its width.
// Key widths are in units (1 to 15): a letter key is 2 units, so every letter row (11 keys = 22 units) lines up.
// Hidden keys pad the shorter rows so their letters sit under the row above. Keys act on release (CLICK_TRIG), so a finger
// sliding off a key types nothing. The bottom row is the page key, the space bar and the return key, the page key and
// the return key of one width, so the space bar stays in the middle.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/draw/lv_draw_private.h"                          // a draw task's area: the return key's smaller word
#include "src/widgets/buttonmatrix/lv_buttonmatrix_private.h"  // the keys' areas, for get_keyboard_key_centre
#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kKeyRows = 4;
constexpr int32_t kKeyHeight = kSpace48 + kSpace2;  // 50
constexpr int32_t kRowGap = kSpace8;
// The rows of keys, kRowGap between them and above and below them.
constexpr int32_t kKeyboardHeight = kKeyRows * kKeyHeight + (kKeyRows - 1) * kRowGap + 2 * kRowGap;
constexpr int32_t kColumnGap = kSpace4;
constexpr int32_t kPadHor = kSpace4;
constexpr int32_t kKeyRadius = 6;
constexpr uint8_t kPressedLighten = LV_OPA_30;
constexpr uint8_t kReturnPressedDarken = LV_OPA_20;
constexpr lv_opa_t kReturnDisabledOpa = LV_OPA_40;  // the dimmed word of a return key with nothing to do

using Ctrl = lv_buttonmatrix_ctrl_t;
constexpr Ctrl kTrig = LV_BUTTONMATRIX_CTRL_CLICK_TRIG;
constexpr Ctrl kOnce = static_cast<Ctrl>(LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
constexpr Ctrl kSpecial = LV_BUTTONMATRIX_CTRL_CUSTOM_1;    // drawn in kColorKeySpecial
constexpr Ctrl kReturnFlag = LV_BUTTONMATRIX_CTRL_CUSTOM_2;  // the return key: drawn in kColorAccent
constexpr Ctrl kHidden = LV_BUTTONMATRIX_CTRL_HIDDEN;

constexpr Ctrl width(int units, Ctrl flags) { return static_cast<Ctrl>(units | flags); }
constexpr Ctrl kLetter = width(2, kOnce);
constexpr Ctrl kGapKey = width(1, kHidden);
constexpr Ctrl kShiftKey = width(3, static_cast<Ctrl>(kOnce | kSpecial));
constexpr Ctrl kBackspaceKey = width(3, static_cast<Ctrl>(kTrig | kSpecial));  // repeats while held
constexpr Ctrl kPageKey = width(4, static_cast<Ctrl>(kOnce | kSpecial));
// The space bar on every page: 14 units between the page key (4) and the return key of the same width (4), so it sits
// exactly in the middle (owner 2026-12-03; the simulator checks it).
constexpr Ctrl kSpaceKey = width(14, kOnce);
constexpr Ctrl kReturnKey = width(4, static_cast<Ctrl>(kOnce | kReturnFlag));

// Each page's key widths, in the order of its keys (get_keyboard_keys).
// The search keyboard's letters: no shift, the page key "123" at the bottom left.
const Ctrl kSearchLettersCtrl[] = {
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    width(4, kHidden), kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kGapKey, kBackspaceKey,
    kPageKey, kSpaceKey, kReturnKey};
const Ctrl kLetterPageCtrl[] = {
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    kShiftKey, kGapKey, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kGapKey, kBackspaceKey,
    kPageKey, kSpaceKey, kReturnKey};
constexpr Ctrl kWideKey = width(3, kOnce);
const Ctrl kSignPageCtrl[] = {
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter, kLetter,
    kPageKey, kGapKey, kWideKey, kWideKey, kWideKey, kWideKey, kWideKey, kGapKey, kBackspaceKey,
    kPageKey, kSpaceKey, kReturnKey};
std::span<const Ctrl> get_key_widths(KeyboardMode mode, KeyboardPage page) {
  switch (to_shown_page(mode, page)) {
    case KeyboardPage::lower:
      if (mode == KeyboardMode::search) return kSearchLettersCtrl;
      return kLetterPageCtrl;
    case KeyboardPage::upper: return kLetterPageCtrl;
    case KeyboardPage::digits:
    case KeyboardPage::symbols: return kSignPageCtrl;
  }
  return kSearchLettersCtrl;
}

struct KeyboardState {
  KeyboardMode mode = KeyboardMode::search;
  ReturnKey return_key;
  std::function<void(const std::string&)> on_text_changed;
  std::function<void(KeyboardPage)> on_page_changed;
  KeyboardPage page = KeyboardPage::lower;
  lv_obj_t* textarea = nullptr;
  lv_obj_t* field = nullptr;  // attach_keyboard's: a tap in it shows the keyboard, a tap outside it hides it
  std::function<void(bool)> on_shown;
  std::vector<const char*> map;    // the page's keys with the return key's word: LVGL keeps the pointer, not a copy
  std::vector<lv_obj_t*> watched;  // objects carrying this keyboard's handlers (its field, text area, scrollers)
};

KeyboardState* get_state(lv_obj_t* keyboard) { return static_cast<KeyboardState*>(lv_obj_get_user_data(keyboard)); }

// The keyboards attach_keyboard connected to a field, alive: a tap outside one's field hides it.
std::vector<lv_obj_t*>& get_attached_keyboards() {
  static std::vector<lv_obj_t*> keyboards;
  return keyboards;
}

std::optional<uint32_t> find_return_key(lv_obj_t* keyboard) {
  const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(keyboard);
  for (uint32_t index = 0; index < matrix->btn_cnt; ++index) {
    if (lv_buttonmatrix_has_button_ctrl(keyboard, index, kReturnFlag)) return index;
  }
  return std::nullopt;
}

bool is_return_enabled(const KeyboardState* state) {
  return !state->return_key.needs_text || (state->textarea != nullptr && *lv_textarea_get_text(state->textarea) != '\0');
}

// The return key dimmed and inert (a disabled button of the matrix) while it has nothing to do.
void refresh_return_key(lv_obj_t* keyboard) {
  const std::optional<uint32_t> index = find_return_key(keyboard);
  if (!index) return;
  const bool is_enabled = is_return_enabled(get_state(keyboard));
  if (is_enabled != lv_buttonmatrix_has_button_ctrl(keyboard, *index, LV_BUTTONMATRIX_CTRL_DISABLED)) return;
  if (is_enabled) {
    lv_buttonmatrix_clear_button_ctrl(keyboard, *index, LV_BUTTONMATRIX_CTRL_DISABLED);
  } else {
    lv_buttonmatrix_set_button_ctrl(keyboard, *index, LV_BUTTONMATRIX_CTRL_DISABLED);
  }
}

void show_page(lv_obj_t* keyboard, KeyboardPage page, bool is_reported = false) {
  KeyboardState* state = get_state(keyboard);
  const KeyboardPage old_page = state->page;
  state->page = to_shown_page(state->mode, page);
  const std::span<const char* const> keys = get_keyboard_keys(state->mode, state->page);
  const std::span<const Ctrl> widths = get_key_widths(state->mode, state->page);
  // One width per key: every entry but the row breaks and the end.
  LV_ASSERT(static_cast<size_t>(std::ranges::count_if(keys, [](const char* key) {
              return *key != '\0' && std::string_view(key) != "\n";
            })) == widths.size());
  state->map.assign(keys.begin(), keys.end());
  for (const char*& key : state->map) {
    if (std::string_view(key) == kKeyReturn) key = state->return_key.word.c_str();
  }
  lv_buttonmatrix_set_map(keyboard, state->map.data());
  lv_buttonmatrix_set_ctrl_map(keyboard, widths.data());
  refresh_return_key(keyboard);
  if (is_reported && state->page != old_page && state->on_page_changed) state->on_page_changed(state->page);
}

void report_text(const KeyboardState* state) {
  if (state->textarea != nullptr && state->on_text_changed) state->on_text_changed(lv_textarea_get_text(state->textarea));
}

// The return key: the keyboard hides, then the field's action (which may build the screen again: nothing after it).
void press_return(lv_obj_t* keyboard) {
  KeyboardState* state = get_state(keyboard);
  if (!is_return_enabled(state)) return;
  const std::function<void()> on_return = state->return_key.on_return;
  set_keyboard_shown(keyboard, false);
  if (on_return) on_return();
}

bool is_page_key(std::string_view key) { return key == kKeyToDigits || key == kKeyToSymbols || key == kKeyToLetters; }

void handle_key(lv_obj_t* keyboard) {
  KeyboardState* state = get_state(keyboard);
  const uint32_t key_index = lv_buttonmatrix_get_selected_button(keyboard);
  if (key_index == LV_BUTTONMATRIX_BUTTON_NONE) return;
  if (lv_buttonmatrix_has_button_ctrl(keyboard, key_index, kReturnFlag)) return press_return(keyboard);
  const char* key_text = lv_buttonmatrix_get_button_text(keyboard, key_index);
  if (key_text == nullptr) return;
  const std::string_view key = key_text;
  const KeyboardPage next_page = get_page_after_key(state->mode, state->page, key);
  if (is_page_key(key) || key == kKeyShift) return show_page(keyboard, next_page, true);
  if (key == kKeyBackspace) {
    if (state->textarea != nullptr) lv_textarea_delete_char(state->textarea);
  } else if (state->textarea != nullptr) {
    lv_textarea_add_text(state->textarea, key_text);
  }
  // Shift lasts one key, as on iOS (before the report, which may build the screen again).
  if (next_page != state->page) show_page(keyboard, next_page, true);
  report_text(state);
}

// A word key (the page keys "123", "#+=", "ABC" and the return key) in font_body, one size smaller than the letters,
// as iOS draws its word keys, centred on the key.
void use_word_font(lv_draw_task_t* task, lv_draw_label_dsc_t* label) {
  label->font = &font_body;
  // The matrix centred the word's area for the letters' font: centre it again for this one.
  lv_point_t size;
  lv_text_get_size(&size, label->text, label->font, label->letter_space, label->line_space, LV_COORD_MAX, label->flag);
  const int32_t centre_x = (task->area.x1 + task->area.x2) / 2;
  const int32_t centre_y = (task->area.y1 + task->area.y2) / 2;
  task->area.x1 = centre_x - size.x / 2;
  task->area.y1 = centre_y - size.y / 2;
  task->area.x2 = task->area.x1 + size.x;
  task->area.y2 = task->area.y1 + size.y;
  task->_real_area = task->area;
}

// The return key as iOS draws it: kColorAccent with a white word in the word keys' font; dimmed while it has nothing
// to do.
void draw_return_key(lv_draw_task_t* task, bool is_enabled, bool is_pressed) {
  if (lv_draw_fill_dsc_t* fill = lv_draw_task_get_fill_dsc(task)) {
    fill->color = !is_enabled  ? kColorKeySpecial
                  : is_pressed ? lv_color_darken(kColorAccent, kReturnPressedDarken)
                               : kColorAccent;
  }
  lv_draw_label_dsc_t* label = lv_draw_task_get_label_dsc(task);
  if (label == nullptr || label->text == nullptr) return;
  label->color = is_enabled ? kColorOnFill : kColorKeyLabel;
  if (!is_enabled) label->opa = kReturnDisabledOpa;
  use_word_font(task, label);
}

// Special keys in kColorKeySpecial; the shift key white with a dark arrow while the upper page shows; the return key.
void draw_key(lv_event_t* e) {
  lv_obj_t* keyboard = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  lv_draw_task_t* task = lv_event_get_draw_task(e);
  const auto* base = static_cast<lv_draw_dsc_base_t*>(lv_draw_task_get_draw_dsc(task));
  if (base->part != LV_PART_ITEMS) return;
  const auto key_index = static_cast<uint32_t>(base->id1);
  const bool is_pressed = lv_buttonmatrix_get_selected_button(keyboard) == key_index &&
                          lv_obj_has_state(keyboard, LV_STATE_PRESSED);
  if (lv_buttonmatrix_has_button_ctrl(keyboard, key_index, kReturnFlag)) {
    return draw_return_key(task, !lv_buttonmatrix_has_button_ctrl(keyboard, key_index, LV_BUTTONMATRIX_CTRL_DISABLED),
                           is_pressed);
  }
  if (!lv_buttonmatrix_has_button_ctrl(keyboard, key_index, kSpecial)) return;
  const char* key_text = lv_buttonmatrix_get_button_text(keyboard, key_index);
  const bool is_active_shift = key_text != nullptr && std::string_view(key_text) == kKeyShift &&
                               get_state(keyboard)->page == KeyboardPage::upper;
  if (lv_draw_fill_dsc_t* fill = lv_draw_task_get_fill_dsc(task)) {
    const lv_color_t color = is_active_shift ? kColorKey : kColorKeySpecial;
    fill->color = is_pressed ? lv_color_lighten(color, kPressedLighten) : color;
  }
  if (lv_draw_label_dsc_t* label = lv_draw_task_get_label_dsc(task)) {
    if (is_active_shift) label->color = kColorKeyLabel;
    if (key_text != nullptr && is_page_key(key_text) && label->text != nullptr) use_word_font(task, label);
  }
}

bool is_inside(const lv_obj_t* obj, const lv_obj_t* ancestor) {
  if (ancestor == nullptr) return false;
  for (const lv_obj_t* at = obj; at != nullptr; at = lv_obj_get_parent(at)) {
    if (at == ancestor) return true;
  }
  return false;
}

// Every tap, from any input device, before the tapped object gets it: a tap outside a shown keyboard and its field
// hides the keyboard (the tapped object then does what it does).
void on_any_tap(lv_event_t* e) {
  auto* tapped = static_cast<lv_obj_t*>(lv_event_get_param(e));
  if (tapped == nullptr) return;
  const std::vector<lv_obj_t*> keyboards = get_attached_keyboards();  // a copy: hiding reports to the screen
  for (lv_obj_t* keyboard : keyboards) {
    if (lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN) || lv_obj_get_screen(keyboard) != lv_obj_get_screen(tapped)) {
      continue;
    }
    if (is_inside(tapped, keyboard) || is_inside(tapped, get_state(keyboard)->field)) continue;
    set_keyboard_shown(keyboard, false);
  }
}

// Hooks on_any_tap to every pointer input device not hooked yet (the panel's from the start; the serial and the
// simulator's fingers come later, so a keyboard's own presses hook them too).
void hook_input_devices() {
  for (lv_indev_t* indev = lv_indev_get_next(nullptr); indev != nullptr; indev = lv_indev_get_next(indev)) {
    if (lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) continue;
    bool is_hooked = false;
    for (uint32_t index = 0; index < lv_indev_get_event_count(indev); ++index) {
      is_hooked = is_hooked || lv_event_dsc_get_cb(lv_indev_get_event_dsc(indev, index)) == on_any_tap;
    }
    if (!is_hooked) lv_indev_add_event_cb(indev, on_any_tap, LV_EVENT_CLICKED, nullptr);
  }
}

// The handlers a keyboard puts on other objects (user data: the keyboard).
void on_text_area_changed(lv_event_t* e) { refresh_return_key(static_cast<lv_obj_t*>(lv_event_get_user_data(e))); }

void on_field_tapped(lv_event_t* e) { set_keyboard_shown(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), true); }

void on_scroll_begin(lv_event_t* e) { set_keyboard_shown(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), false); }

void on_watched_deleted(lv_event_t* e) {
  KeyboardState* state = get_state(static_cast<lv_obj_t*>(lv_event_get_user_data(e)));
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  std::erase(state->watched, obj);
  if (state->textarea == obj) state->textarea = nullptr;
  if (state->field == obj) state->field = nullptr;
}

constexpr lv_event_cb_t kWatchCallbacks[] = {on_text_area_changed, on_field_tapped, on_scroll_begin, on_watched_deleted};

// Calls cb on obj's code events with the keyboard as user data, until the keyboard or obj is deleted.
void watch(lv_obj_t* keyboard, lv_obj_t* obj, lv_event_cb_t cb, lv_event_code_t code) {
  KeyboardState* state = get_state(keyboard);
  if (std::ranges::find(state->watched, obj) == state->watched.end()) {
    state->watched.push_back(obj);
    lv_obj_add_event_cb(obj, on_watched_deleted, LV_EVENT_DELETE, keyboard);
  }
  lv_obj_add_event_cb(obj, cb, code, keyboard);
}

void on_keyboard_deleted(lv_event_t* e) {
  lv_obj_t* keyboard = lv_event_get_current_target_obj(e);
  auto* state = static_cast<KeyboardState*>(lv_event_get_user_data(e));
  for (lv_obj_t* obj : state->watched) {
    for (const lv_event_cb_t cb : kWatchCallbacks) lv_obj_remove_event_cb_with_user_data(obj, cb, keyboard);
  }
  std::erase(get_attached_keyboards(), keyboard);
  // LVGL still reads the map after LV_EVENT_DELETE (an input device's reset refreshes the pressed matrix): a static
  // one from here on, before this keyboard's own goes.
  lv_buttonmatrix_set_map(keyboard, get_keyboard_keys(KeyboardMode::search, KeyboardPage::lower).data());
  lv_obj_set_user_data(keyboard, nullptr);  // nothing reads the state once it is gone
  delete state;
}

}  // namespace

lv_obj_t* make_keyboard(lv_obj_t* parent, KeyboardMode mode, ReturnKey return_key,
                        std::function<void(const std::string&)> on_text_changed,
                        std::function<void(KeyboardPage)> on_page_changed) {
  lv_obj_t* keyboard = lv_buttonmatrix_create(parent);
  lv_obj_remove_style_all(keyboard);
  lv_obj_set_size(keyboard, LV_PCT(100), kKeyboardHeight);
  lv_obj_set_style_bg_color(keyboard, kColorKeyboard, 0);
  lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_ver(keyboard, kRowGap, 0);
  lv_obj_set_style_pad_hor(keyboard, kPadHor, 0);
  lv_obj_set_style_pad_row(keyboard, kRowGap, 0);
  lv_obj_set_style_pad_column(keyboard, kColumnGap, 0);
  lv_obj_set_style_bg_color(keyboard, kColorKey, LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard, lv_color_lighten(kColorKey, kPressedLighten),
                            static_cast<lv_style_selector_t>(LV_PART_ITEMS) | LV_STATE_PRESSED);
  lv_obj_set_style_radius(keyboard, kKeyRadius, LV_PART_ITEMS);
  lv_obj_set_style_text_font(keyboard, &font_title2, LV_PART_ITEMS);
  tags::tag(keyboard, tags::Kind::widget);
  lv_obj_set_style_text_color(keyboard, kColorKeyLabel, LV_PART_ITEMS);
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
  lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_CLICK_FOCUSABLE);  // typing must not take focus from the text area

  auto* state = new KeyboardState{};
  state->mode = mode;
  state->return_key = std::move(return_key);
  state->on_text_changed = std::move(on_text_changed);
  state->on_page_changed = std::move(on_page_changed);
  lv_obj_set_user_data(keyboard, state);
  lv_obj_add_event_cb(keyboard, on_keyboard_deleted, LV_EVENT_DELETE, state);
  lv_obj_add_event_cb(
      keyboard, [](lv_event_t* e) { handle_key(static_cast<lv_obj_t*>(lv_event_get_current_target(e))); },
      LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(keyboard, [](lv_event_t*) { hook_input_devices(); }, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(keyboard, draw_key, LV_EVENT_DRAW_TASK_ADDED, nullptr);
  show_page(keyboard, KeyboardPage::lower);
  return keyboard;
}

void set_keyboard_textarea(lv_obj_t* keyboard, lv_obj_t* textarea) {
  get_state(keyboard)->textarea = textarea;
  if (textarea != nullptr) watch(keyboard, textarea, on_text_area_changed, LV_EVENT_VALUE_CHANGED);
  refresh_return_key(keyboard);
}

void set_keyboard_page(lv_obj_t* keyboard, KeyboardPage page) { show_page(keyboard, page); }

void attach_keyboard(lv_obj_t* keyboard, lv_obj_t* field, lv_obj_t* textarea, bool is_shown,
                     std::function<void(bool)> on_shown) {
  KeyboardState* state = get_state(keyboard);
  set_keyboard_textarea(keyboard, textarea);
  state->field = field;
  lv_obj_add_flag(field, LV_OBJ_FLAG_CLICKABLE);
  watch(keyboard, field, on_field_tapped, LV_EVENT_CLICKED);
  watch(keyboard, textarea, on_field_tapped, LV_EVENT_CLICKED);
  get_attached_keyboards().push_back(keyboard);
  hook_input_devices();
  set_keyboard_shown(keyboard, is_shown);
  state->on_shown = std::move(on_shown);  // after: the screen's own choice is no change to report
}

void hide_keyboard_on_scroll(lv_obj_t* keyboard, lv_obj_t* scroller) {
  watch(keyboard, scroller, on_scroll_begin, LV_EVENT_SCROLL_BEGIN);
}

void set_keyboard_shown(lv_obj_t* keyboard, bool is_shown) {
  KeyboardState* state = get_state(keyboard);
  const bool was_shown = !lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  if (is_shown) {
    lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  }
  // Focus goes with the keyboard: LVGL's FOCUSED also starts the cursor's blink on its "on" half, so it shows at once.
  if (state->textarea != nullptr) {
    lv_obj_send_event(state->textarea, is_shown ? LV_EVENT_FOCUSED : LV_EVENT_DEFOCUSED, nullptr);
  }
  if (was_shown != is_shown && state->on_shown) state->on_shown(is_shown);
}

bool is_keyboard_shown(lv_obj_t* keyboard) { return !lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN); }

std::optional<lv_point_t> get_keyboard_key_centre(lv_obj_t* obj, std::string_view key) {
  if (obj == nullptr || !lv_obj_check_type(obj, &lv_buttonmatrix_class) || lv_obj_get_user_data(obj) == nullptr) {
    return std::nullopt;
  }
  const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(obj);
  lv_area_t coords;
  lv_obj_get_coords(obj, &coords);
  for (uint32_t index = 0; index < matrix->btn_cnt; ++index) {
    if (lv_buttonmatrix_has_button_ctrl(obj, index, kHidden)) continue;
    const char* text = lv_buttonmatrix_get_button_text(obj, index);
    if (text == nullptr || std::string_view(text) != key) continue;
    const lv_area_t& area = matrix->button_areas[index];
    return lv_point_t{coords.x1 + (area.x1 + area.x2) / 2, coords.y1 + (area.y1 + area.y2) / 2};
  }
  return std::nullopt;
}

}  // namespace ui_kit
