// The first-run setup as the real app runs it (app::start_app on the demo radio; the screens are the setup slice's):
//   setup                     nothing saved: the Wi-Fi list with the demo's three networks (Hemma, Grannen, Kontoret)
//   setup.long_name           a 32-letter name and six more: the long name is cut with "…" before the lock, the list
//                             scrolls and its thumb stands 8 px from the right edge
//   setup.non_latin           "Café 網" (a letter Saira lacks): the row still taps and joins with the finger
//   setup.joining             an open network joins: its row says "Joining…", no row responds
//   setup.joining.rescan      TRY AGAIN after a scan that changed the list's order: Joining… is on the joined network
//   setup.password            "Hemma" tapped: the password page (a locked network), the keyboard pinned at the bottom
//   setup.password.joining    the password sent, the router silent: "Joining…" under the field, the keys dead
//   setup.password.wrong      the router refuses the password: the page again, the text kept, the refusal in warn
//   setup.unusable            nothing saved, the router down, the open network "Grannen" tapped: "Can't join the
//                             network" under the header "Grannen"
//   setup.unusable.retry      the router comes back, TRY AGAIN joins: HOME shows
//   setup.5ghz                "Don't see your network?": the 5 GHz help page
//   setup.5ghz.back           its BACK returns to the list
//   setup.offline             "Hemma" saved but the router down: the boot screen says NETWORK JOINING, runs out its
//                             15 s, says CAN'T JOIN, and HOME shows (the frame's tabs); the network keeps retrying in
//                             the background, the list never shows
// Walk (tools/sim.sh walk setup.join; shots in build/sim-walks/setup.join/): the finger taps "Hemma", types the
// password and taps Join: the setup ends and the frame shows (HOME).
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/boot_sequence.h"
#include "app/model/setup_flow.h"
#include "copy/copy.h"
#include "demo/demo_wifi_radio.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_walk_steps.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/text_case.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

using copy::CopyId;

std::string word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

void fail(const std::string& what) { set_sim_scenario_failed("setup: " + what); }

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) fail(what);
}

bool expect_text(const std::string& text, const char* what) {
  if (app::find_label_centre(text)) return true;
  fail(std::string(what) + ": no visible text '" + text + "'");
  return false;
}

// ---- Finding things on the screen ----

std::string get_shown_text(lv_obj_t* obj) {
  const char* text = lv_obj_check_type(obj, &lv_label_class) ? lv_label_get_text(obj) : nullptr;
  return text != nullptr ? text : "";
}

// The first visible label under obj whose text is `text` (or its upper-case form).
lv_obj_t* find_label_in(lv_obj_t* obj, const std::string& text) {
  if (obj == nullptr || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) || lv_obj_check_type(obj, &lv_textarea_class)) {
    return nullptr;
  }
  if (lv_obj_check_type(obj, &lv_label_class)) {
    const std::string shown = get_shown_text(obj);
    if (shown == text || shown == ui_kit::to_upper_latin1(text)) return obj;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_label_in(lv_obj_get_child(obj, static_cast<int32_t>(index)), text)) return found;
  }
  return nullptr;
}

lv_obj_t* find_label(const std::string& text) {
  lv_obj_update_layout(lv_screen_active());
  return find_label_in(lv_screen_active(), text);
}

// The first visible label under obj whose text starts with `prefix` and ends in the cut "…".
lv_obj_t* find_cut_label(lv_obj_t* obj, const std::string& prefix) {
  if (obj == nullptr || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return nullptr;
  const std::string shown = get_shown_text(obj);
  if (shown.starts_with(prefix) && shown.ends_with("\xE2\x80\xA6")) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_cut_label(lv_obj_get_child(obj, static_cast<int32_t>(index)), prefix)) return found;
  }
  return nullptr;
}

lv_area_t area_of(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

lv_obj_t* get_clickable_ancestor(lv_obj_t* obj) {
  while (obj != nullptr && !lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE)) obj = lv_obj_get_parent(obj);
  return obj;
}

// The list row that shows this text: its first ancestor as wide as the list (440 px) and a row tall.
lv_obj_t* find_row(const std::string& text) {
  for (lv_obj_t* at = find_label(text); at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_get_width(at) == 440 && lv_obj_get_height(at) >= ui_kit::kRowHeight) return at;
  }
  return nullptr;
}

lv_obj_t* find_object(lv_obj_t* obj, const lv_obj_class_t* object_class, bool needs_user_data) {
  if (obj == nullptr) return nullptr;
  if (lv_obj_check_type(obj, object_class) && (!needs_user_data || lv_obj_get_user_data(obj) != nullptr)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_object(lv_obj_get_child(obj, static_cast<int32_t>(index)), object_class, needs_user_data)) {
      return found;
    }
  }
  return nullptr;
}

lv_obj_t* get_keyboard() {
  lv_obj_update_layout(lv_screen_active());
  return find_object(lv_screen_active(), &lv_buttonmatrix_class, true);
}

lv_obj_t* get_textarea() { return find_object(lv_screen_active(), &lv_textarea_class, false); }

// The scroll column of a page: the first scrollable child of the screen.
lv_obj_t* get_page_column() {
  lv_obj_t* screen = lv_screen_active();
  for (uint32_t index = 0; index < lv_obj_get_child_count(screen); ++index) {
    lv_obj_t* child = lv_obj_get_child(screen, static_cast<int32_t>(index));
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_SCROLLABLE)) return child;
  }
  return nullptr;
}

lv_obj_t* get_header() { return lv_obj_get_child(lv_screen_active(), 1); }

// ---- Checks ----

// The palette is the one the run asked for (SIM_LIGHT=1: light): the page's background and its status bar line.
void check_palette(const char* what) {
  const std::string name(what);
  expect(is_sim_pixel(240, 200, ui_kit::kColorBackground), name + ": (240, 200) is not the background");
  expect(is_sim_pixel(240, 31, ui_kit::kColorSeparator), name + ": (240, 31) is not the separator");
  if (ui_kit::get_appearance() == ui_kit::Appearance::light) {
    expect(is_sim_pixel(240, 200, lv_color_hex(0xFFFFFF)), name + ": (240, 200) is not #FFFFFF in light");
    expect(is_sim_pixel(240, 31, lv_color_hex(0x80CEDF)), name + ": (240, 31) is not #80CEDF in light");
  }
}

// A network's name is shown as given, never in the label, button or title roles (they upper-case it).
void check_name_roles(lv_obj_t* obj, const std::string& name_upper, const std::string& name) {
  const ui_kit::tags::Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->kind == ui_kit::tags::Kind::text && lv_obj_check_type(obj, &lv_label_class) &&
      (tag->role == ui_kit::Role::label || tag->role == ui_kit::Role::button || tag->role == ui_kit::Role::title) &&
      ui_kit::to_upper_latin1(get_shown_text(obj)).find(name_upper) != std::string::npos) {
    fail("the name '" + name + "' is in a label, button or title role: '" + get_shown_text(obj) + "'");
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    check_name_roles(lv_obj_get_child(obj, static_cast<int32_t>(index)), name_upper, name);
  }
}

// A visible label under obj that shows this name as given, whole or cut with "…".
bool is_name_shown(lv_obj_t* obj, const std::string& name) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return false;
  const std::string shown = get_shown_text(obj);
  const std::string_view ellipsis = "\xE2\x80\xA6";
  if (shown == name || (shown.size() > ellipsis.size() && shown.ends_with(ellipsis) &&
                        name.starts_with(shown.substr(0, shown.size() - ellipsis.size())))) {
    return true;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (is_name_shown(lv_obj_get_child(obj, static_cast<int32_t>(index)), name)) return true;
  }
  return false;
}

// Wherever the screen says one of these names, it is not in an upper-casing role (also on a screen that may not say it).
void check_names_never_upper_cased(std::initializer_list<std::string> names) {
  lv_obj_update_layout(lv_screen_active());
  for (const std::string& name : names) check_name_roles(lv_screen_active(), ui_kit::to_upper_latin1(name), name);
}

// The screen shows each of these names, as given.
void check_names_as_given(std::initializer_list<std::string> names) {
  check_names_never_upper_cased(names);
  for (const std::string& name : names) {
    expect(is_name_shown(lv_screen_active(), name), "the name '" + name + "' is not shown as given");
  }
}

// A network's row: its line spans x 20..459 and its glyphs end at x <= 460.
void check_network_row(const std::string& name) {
  lv_obj_t* row = find_row(name);
  if (row == nullptr) return fail("no row for '" + name + "'");
  const lv_area_t area = area_of(row);
  expect(area.x1 == 20 && area.x2 == 459,
         "the row '" + name + "' spans x " + std::to_string(area.x1) + ".." + std::to_string(area.x2) + ", not 20..459");
  for (uint32_t index = 1; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* glyph = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_has_flag(glyph, LV_OBJ_FLAG_HIDDEN)) continue;
    expect(area_of(glyph).x2 <= 460, "a glyph of the row '" + name + "' ends at x " + std::to_string(area_of(glyph).x2));
  }
}

// The scroll thumb of the page's column: 2 px wide, 8 px from the right edge (x 470..471).
void check_scroll_thumb(lv_obj_t* column) {
  lv_area_t horizontal{}, vertical{};
  lv_obj_get_scrollbar_area(column, &horizontal, &vertical);
  expect(vertical.x1 == 470 && vertical.x2 == 471, "the scroll thumb stands at x " + std::to_string(vertical.x1) + ".." +
                                                        std::to_string(vertical.x2) + ", not 470..471");
}

// ---- Scenarios ----

void start_list(const AppStart& start) {
  start_sim_finger();  // before the app: its keyboard hooks every pointer it finds
  start_sim_app(start);
  advance_sim_app(3'000);  // the demo radio's scan answers
  lv_obj_update_layout(lv_screen_active());
}

bool walk(WalkSteps& steps) {
  const std::vector<SimStep> taken = steps.take();
  const bool is_ok = run_sim_walk(taken);
  lv_obj_update_layout(lv_screen_active());
  return is_ok;
}

void open_list() {
  start_list({.has_saved_network = false});
  if (!expect_text(word(CopyId::wifi_choose), "the list's header") || !expect_text("Hemma", "the list") ||
      !expect_text("Grannen", "the list") || !expect_text("Kontoret", "the list")) {
    return;
  }
  check_page_layout("setup list layout");
  check_palette("setup list");
  check_names_as_given({"Hemma", "Grannen", "Kontoret"});
  lv_obj_t* label = find_label(word(CopyId::wifi_choose));
  expect(label != nullptr && area_of(label).x1 == 20, "the list label does not start at x 20");
  lv_obj_t* title = find_label(word(CopyId::setup_wifi_title));
  expect(title != nullptr && area_of(title).x1 == 20, "the header title does not start at x 20");
  expect(lv_obj_get_child_count(get_header()) == 1, "the first-run header has a back");
  for (const char* name : {"Hemma", "Grannen", "Kontoret"}) check_network_row(name);
  lv_obj_t* last = find_row(word(CopyId::wifi_not_listed));
  lv_obj_t* hemma = find_row("Hemma");
  if (last == nullptr || hemma == nullptr) return fail("no not-listed row");
  lv_obj_t* networks_group = lv_obj_get_parent(hemma);
  lv_obj_t* other_group = lv_obj_get_parent(last);
  expect(area_of(last).x1 == 20 && area_of(last).x2 == 459, "the not-listed row does not span x 20..459");
  expect(lv_obj_get_child(lv_obj_get_parent(other_group), -1) == other_group, "the not-listed group is not last");
  const int32_t between = area_of(other_group).y1 - (area_of(networks_group).y2 + 1);
  expect(between == 24, "the not-listed group is " + std::to_string(between) + " px under the networks, not 24");
}

void open_long_name() {
  const std::string long_name(32, 'W');
  std::vector<network::AccessPoint> extra{{long_name, -50, true}};
  for (int number = 1; number <= 6; ++number) extra.push_back({"N\xC3\xA4t " + std::to_string(number), -70, true});
  start_list({.has_saved_network = false, .extra_networks = extra});
  lv_obj_t* cut = find_cut_label(lv_screen_active(), "WWW");
  if (cut == nullptr) return fail("the 32-letter name is not cut with \xE2\x80\xA6 on one line");
  const lv_area_t cut_area = area_of(cut);
  lv_obj_t* row = get_clickable_ancestor(cut);
  if (row == nullptr || lv_obj_get_child_count(row) < 3) return fail("the long name's row has no lock and fan");
  const lv_area_t lock = area_of(lv_obj_get_child(row, 1));
  expect(cut_area.x2 <= lock.x1 - 8, "the cut name ends at x " + std::to_string(cut_area.x2) + ", the lock starts at x " +
                                          std::to_string(lock.x1));
  expect(lv_area_get_height(&cut_area) <= ui_kit::line_box(ui_kit::Role::item), "the long name is on more than one line");
  for (uint32_t index = 1; index < lv_obj_get_child_count(row); ++index) {
    expect(area_of(lv_obj_get_child(row, static_cast<int32_t>(index))).x2 <= 460,
           "a glyph of the long name's row ends past x 460");
  }
  lv_obj_t* column = get_page_column();
  expect(column != nullptr && lv_obj_get_scroll_bottom(column) > 0, "the list does not scroll");
  if (column != nullptr) check_scroll_thumb(column);
  check_page_layout("setup long name layout");
  check_names_as_given({long_name, "N\xC3\xA4t 1"});
}

// The label showing `name` draws something where `letter` (not in the font; `before` is the text left of it) stands.
void check_placeholder(const std::string& name, const std::string& before, uint32_t letter) {
  lv_obj_t* label = find_label(name);
  if (label == nullptr) return fail("the non-Latin name is not listed for the screenshot");
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  lv_font_glyph_dsc_t glyph{};
  expect(!lv_font_get_glyph_dsc(font, &glyph, letter, 0) && glyph.is_placeholder,
         "the letter is in the font: no placeholder to show");
  const lv_area_t area = area_of(label);
  const int32_t left = area.x1 + ui_kit::text_width(ui_kit::Role::item, before);
  lv_refr_now(nullptr);
  bool is_drawn = false;
  for (int32_t x = left; x < left + glyph.adv_w && x <= area.x2; ++x) {
    for (int32_t y = area.y1; y <= area.y2; ++y) is_drawn = is_drawn || !is_sim_pixel(x, y, ui_kit::kColorBackground);
  }
  expect(is_drawn, "no placeholder glyph is drawn for the letter Saira lacks");
}

void open_non_latin() {
  const std::string name = "Caf\xC3\xA9 \xE7\xB6\xB2";  // Café 網
  start_list({.has_saved_network = false, .extra_networks = {{name, -50, true}}});
  if (find_label(name) == nullptr) return fail("the non-Latin name is not listed");
  check_names_as_given({name});
  WalkSteps steps("setup.non_latin", copy::Language::en);
  steps.tap(name, {}, 600);
  steps.type_password({});
  steps.tap_key(word(CopyId::join), {}, 3'000);
  steps.expect(word(CopyId::tab_home));
  if (!walk(steps)) return;
  // For the screenshot: the list again, the letter Saira lacks drawn as LVGL's placeholder box.
  start_list({.has_saved_network = false, .extra_networks = {{name, -50, true}}});
  check_placeholder(name, "Caf\xC3\xA9 ", 0x7DB2);
}

void open_joining() {
  start_list({.has_saved_network = false, .has_wifi = false});
  WalkSteps steps("setup.joining", copy::Language::en);
  steps.tap("Grannen", {}, 1'000);
  if (!walk(steps)) return;
  lv_obj_t* row = find_row(word(CopyId::wifi_joining));
  if (row == nullptr) return fail("no row says '" + word(CopyId::wifi_joining) + "' while Grannen joins");
  expect(find_label("Grannen") != nullptr, "the joining row lost its name");
  for (uint32_t index = 1; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (!lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) && !lv_obj_check_type(child, &lv_label_class)) {
      fail("the joining row still shows a glyph");
    }
  }
  lv_obj_t* not_listed = find_row(word(CopyId::wifi_not_listed));
  expect(not_listed != nullptr && !lv_obj_has_flag(not_listed, LV_OBJ_FLAG_CLICKABLE),
         "the not-listed row still takes taps while a network joins");
  check_names_as_given({"Grannen"});
  WalkSteps again("setup.joining", copy::Language::en);
  again.tap("Hemma", {}, 600);
  if (!walk(again)) return;
  expect(app::find_label_centre(word(CopyId::wifi_choose)).has_value(), "a tap on Hemma while Grannen joins left the list");
  expect(!app::find_label_centre(word(CopyId::password)).has_value(), "the password page opened while Grannen joins");
  check_page_layout("setup joining layout");
}

// The finger takes "Hemma" and opens the password page.
bool open_password_page(const AppStart& start) {
  start_list(start);
  WalkSteps steps("setup.password", copy::Language::en);
  steps.tap("Hemma", {}, 600);
  return walk(steps) && expect_text(word(CopyId::join), "the password page");
}

void open_password() {
  if (!open_password_page({.has_saved_network = false})) return;
  check_page_layout("setup password layout");
  check_names_as_given({"Hemma"});
  lv_obj_t* keyboard = get_keyboard();
  if (keyboard == nullptr) return fail("no keyboard on the password page");
  expect(area_of(keyboard).y2 == 479, "the keyboard's bottom is at y " + std::to_string(area_of(keyboard).y2) + ", not 479");
  expect(!ui_kit::is_return_key_enabled(keyboard), "JOIN is ready with nothing typed");

  WalkSteps letters("setup.password", copy::Language::en);
  letters.type("demo");
  if (!walk(letters)) return;
  expect(!ui_kit::is_return_key_enabled(keyboard), "JOIN is ready after 'demo' (too short for WPA)");

  WalkSteps digits("setup.password", copy::Language::en);
  digits.tap("123").type("1234");
  if (!walk(digits)) return;
  expect(ui_kit::is_return_key_enabled(keyboard), "JOIN is not ready after 'demo1234'");

  // A tap outside the field (on the label) leaves the keyboard up: it is pinned.
  WalkSteps outside("setup.password", copy::Language::en);
  outside.tap(word(CopyId::password));
  if (!walk(outside)) return;
  expect(get_keyboard() != nullptr && ui_kit::is_keyboard_shown(get_keyboard()), "a tap on the label hid the keyboard");

  // The SHOW toggle (copy "Show", drawn SHOW) turns into HIDE once tapped.
  WalkSteps show("setup.password", copy::Language::en);
  show.tap(word(CopyId::show_password));
  if (!walk(show)) return;
  if (!expect_text(word(CopyId::hide_password), "the toggle after a tap")) return;
  expect(!app::find_label_centre(word(CopyId::show_password)).has_value(), "the toggle still reads SHOW after a tap");
  check_page_layout("setup password shown layout");
}

// Whether a finger held on the keyboard's 'q' shows the pressed fill (accent_fill) there; the finger lifts again.
std::optional<bool> is_held_key_filled(lv_obj_t* keyboard) {
  const auto key = ui_kit::get_keyboard_key_centre(keyboard, "q");
  if (!key) return std::nullopt;
  SimStep hold{.drag = std::array<int32_t, 4>{key->x, key->y, key->x, key->y}, .wait_ms = 100};
  hold.is_held = true;
  if (!run_sim_walk(std::vector<SimStep>{hold})) return std::nullopt;
  bool is_filled = false;
  for (int32_t x = key->x - 10; x <= key->x + 10; x += 2) {
    for (int32_t y = key->y - 10; y <= key->y + 10; y += 2) {
      is_filled = is_filled || is_sim_pixel(x, y, ui_kit::kColorAccentFill);
    }
  }
  if (!run_sim_walk(std::vector<SimStep>{SimStep{.is_release = true, .wait_ms = 100}})) return std::nullopt;
  return is_filled;
}

void open_password_joining() {
  if (!open_password_page({.has_saved_network = false, .has_wifi = false})) return;
  // The positive control: the same check sees the pressed fill on the keyboard while it is enabled.
  lv_obj_t* enabled = get_keyboard();
  if (enabled == nullptr) return fail("no keyboard before joining");
  expect(is_held_key_filled(enabled) == true, "a finger on a key of the enabled keyboard shows no pressed fill");
  if (lv_obj_t* textarea = get_textarea()) lv_textarea_delete_char(textarea);  // the 'q' the lifted finger typed
  WalkSteps steps("setup.password.joining", copy::Language::en);
  steps.type_password({});
  steps.tap_key(word(CopyId::join), {}, 1'000);
  if (!walk(steps)) return;
  lv_obj_t* joining = find_label(word(CopyId::wifi_joining));
  if (joining == nullptr) return fail("no '" + word(CopyId::wifi_joining) + "' under the field while joining");
  expect(lv_color_to_u16(lv_obj_get_style_text_color(joining, LV_PART_MAIN)) ==
             lv_color_to_u16(ui_kit::kColorSecondaryLabel),
         "the joining line is not dim");
  lv_obj_t* keyboard = get_keyboard();
  if (keyboard == nullptr) return fail("no keyboard while joining");
  expect(!ui_kit::is_return_key_enabled(keyboard), "JOIN is ready while joining");
  expect(is_held_key_filled(keyboard) == false, "a finger on a key of the disabled keyboard shows the pressed fill");
  check_page_layout("setup password joining layout");
  check_names_as_given({"Hemma"});
}

void open_password_wrong() {
  if (!open_password_page({.has_saved_network = false})) return;
  WalkSteps steps("setup.password.wrong", copy::Language::en);
  steps.type("wrongpass").tap("123").type("1");
  steps.tap_key(word(CopyId::join), {}, 2'000);
  if (!walk(steps)) return;
  expect(find_label("Hemma") != nullptr, "the password page does not show 'Hemma' after a refusal");
  lv_obj_t* textarea = get_textarea();
  lv_obj_t* error = find_label(word(CopyId::wifi_wrong_password));
  lv_obj_t* keyboard = get_keyboard();
  if (textarea == nullptr || error == nullptr || keyboard == nullptr) return fail("no text area, refusal line or keyboard");
  expect(std::string(lv_textarea_get_text(textarea)) == "wrongpass1", "the typed text was not kept");
  expect(area_of(error).y2 < area_of(keyboard).y1, "the refusal is not above the keyboard");
  expect(lv_color_to_u16(lv_obj_get_style_border_color(lv_obj_get_parent(textarea), LV_PART_MAIN)) ==
             lv_color_to_u16(ui_kit::kColorWarn),
         "the field's border is not warn");
  expect(lv_color_to_u16(lv_obj_get_style_text_color(error, LV_PART_MAIN)) == lv_color_to_u16(ui_kit::kColorWarn),
         "the refusal is not in warn");
  expect(area_of(keyboard).y2 == 479, "the keyboard's bottom is at y " + std::to_string(area_of(keyboard).y2) + ", not 479");
  // The last row of keys (the space bar's) ends 8 px above the screen's bottom: y 471, its centre y 445.
  const auto space = ui_kit::get_keyboard_key_centre(keyboard, " ");
  expect(space.has_value() && space->y + 26 == 471, "the keyboard's last row does not end at y 471");
  check_page_layout("setup password wrong layout");
  check_names_as_given({"Hemma"});
}

bool reach_unusable() {
  start_list({.has_saved_network = false, .has_wifi = false});
  if (!tap_sim_text("Grannen")) return false;  // an open network: the router is down
  advance_sim_app(app::kJoinTimeoutMs + 2'000);  // the join fails (or runs out its 20 s)
  lv_obj_update_layout(lv_screen_active());
  return expect_text(word(CopyId::wifi_cant_join_detail), "the unusable page") &&
         expect_text(word(CopyId::try_again), "the unusable page");
}

// Grannen is picked from the list as it was before a new scan answered: the answer puts a stronger network first, and
// TRY AGAIN must still say "Joining…" on Grannen's row.
void open_joining_rescan() {
  if (!reach_unusable()) return;
  demo::DemoWifiRadio* radio = get_sim_radio();
  if (radio == nullptr) return fail("no radio");
  radio->add_network({"Stugan", -30, true});
  // The header's back, then Grannen at once: the scan the list started has not answered yet.
  lv_obj_send_event(lv_obj_get_child(get_header(), 0), LV_EVENT_CLICKED, nullptr);
  lv_obj_update_layout(lv_screen_active());
  if (find_label("Stugan") != nullptr) return fail("the new scan answered before the tap");
  if (!tap_sim_text("Grannen")) return;
  advance_sim_app(app::kJoinTimeoutMs + 2'000);
  lv_obj_update_layout(lv_screen_active());
  if (!tap_sim_text(word(CopyId::try_again))) return;
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* row = find_row(word(CopyId::wifi_joining));
  if (row == nullptr) return fail("no row says '" + word(CopyId::wifi_joining) + "' after TRY AGAIN");
  expect(find_label("Stugan") != nullptr, "the list is not the new scan's");
  expect(find_label_in(row, "Grannen") != nullptr, "the row that says Joining\xE2\x80\xA6 is not Grannen's");
}

void open_unusable() {
  if (!reach_unusable()) return;
  check_page_layout("setup unusable layout");
  check_names_as_given({"Grannen"});
  lv_obj_t* header_title = find_label("Grannen");
  const ui_kit::tags::Tag* tag = header_title != nullptr ? ui_kit::tags::get_tag(header_title) : nullptr;
  expect(header_title != nullptr && tag != nullptr && tag->role == ui_kit::Role::item,
         "the header does not show 'Grannen' in the item role");
  lv_obj_t* title = find_label(word(CopyId::wifi_cant_join_unnamed));
  expect(title != nullptr && area_of(title).x1 == 20, "the page title does not start at x 20");
  lv_obj_t* button = get_clickable_ancestor(find_label(word(CopyId::try_again)));
  if (button == nullptr) return fail("no TRY AGAIN button");
  const lv_area_t area = area_of(button);
  expect(area.x1 == 20 && lv_area_get_width(&area) == 440, "TRY AGAIN is not 440 wide at x 20");
}

void open_unusable_retry() {
  if (!reach_unusable()) return;
  check_names_as_given({"Grannen"});
  if (demo::DemoWifiRadio* radio = get_sim_radio()) radio->set_router_down(false);
  if (!tap_sim_text(word(CopyId::try_again))) return;
  advance_sim_app(2'000);
  lv_obj_update_layout(lv_screen_active());
  expect_text(word(CopyId::tab_home), "HOME after TRY AGAIN");
}

// The 5 GHz help page ("Don't see your network?" tapped); false when it is not up.
bool reach_5ghz() {
  start_list({.has_saved_network = false});
  if (!tap_sim_text(word(CopyId::wifi_not_listed))) return false;
  advance_sim_app(300);
  lv_obj_update_layout(lv_screen_active());
  return expect_text(word(CopyId::wifi_5ghz_detail), "the 5 GHz page") &&
         expect_text(word(CopyId::wifi_5ghz_fix), "the 5 GHz page") && expect_text(word(CopyId::back), "the 5 GHz header");
}

void open_5ghz() {
  if (!reach_5ghz()) return;
  check_page_layout("setup 5ghz layout");
  expect(lv_obj_get_child_count(get_header()) == 1, "the 5 GHz header shows more than its back");
  lv_obj_t* detail = find_label(word(CopyId::wifi_5ghz_detail));
  lv_obj_t* fix = find_label(word(CopyId::wifi_5ghz_fix));
  if (detail != nullptr && fix != nullptr) {
    expect(area_of(detail).x1 == 20 && area_of(fix).x1 == 20, "the 5 GHz text is not left aligned at x 20");
    const int32_t between = area_of(fix).y1 - (area_of(detail).y2 + 1);
    expect(between == 16, "the 5 GHz sentences are " + std::to_string(between) + " px apart, not 16");
  }
  lv_obj_t* column = get_page_column();
  for (uint32_t index = 0; column != nullptr && index < lv_obj_get_child_count(column); ++index) {
    expect(!lv_obj_has_flag(lv_obj_get_child(column, static_cast<int32_t>(index)), LV_OBJ_FLAG_CLICKABLE),
           "the 5 GHz page has a button");
  }
}

void open_5ghz_back() {
  if (!reach_5ghz() || !tap_sim_text(word(CopyId::back))) return;
  advance_sim_app(300);
  lv_obj_update_layout(lv_screen_active());
  expect_text(word(CopyId::wifi_choose), "the list after BACK");
  check_names_as_given({"Hemma", "Grannen", "Kontoret"});
  check_page_layout("setup 5ghz back layout");
}

void open_offline() {
  start_sim_app({.has_wifi = false});
  run_sim_frames(1'500);  // the boot lines type
  // The saved network joins on the boot screen (no joining page): NETWORK JOINING, no Wi-Fi list.
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text(word(CopyId::boot_joining), "the boot screen's NETWORK JOINING")) return;
  if (app::find_label_centre(word(CopyId::wifi_choose))) {
    set_sim_scenario_failed("setup: the Wi-Fi list shows while a saved network joins at boot");
  }
  check_names_never_upper_cased({"Hemma"});  // the boot screen names it as given
  // The saved network never answers: CAN'T JOIN on the boot screen, then HOME (the network keeps retrying).
  advance_sim_app(app::kBootJoinMs + app::kBootCantJoinMs + 2'000);
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text(word(CopyId::tab_home), "HOME after the timeout") ||
      !expect_text(word(CopyId::tab_settings), "HOME after the timeout")) {
    return;
  }
  if (app::find_label_centre(word(CopyId::wifi_choose))) {
    set_sim_scenario_failed("setup: the Wi-Fi list shows although a network is saved");
  }
  check_names_never_upper_cased({"Hemma"});
  check_page_layout("setup offline layout");
}

std::vector<SimStep> make_join_walk() {
  WalkSteps steps("setup.join", copy::Language::en);
  steps.expect(word(CopyId::wifi_choose));
  steps.tap("Hemma", "password", 600);
  steps.type_password("typed");
  steps.tap_key(word(CopyId::join), {}, 3'000);
  steps.expect(word(CopyId::tab_home)).expect(word(CopyId::tab_settings));
  steps.wait(300, "home");
  return steps.take();
}

}  // namespace

void add_sim_scenarios_setup(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "setup", open_list);
  add_sim_scenario(scenarios, "setup.long_name", open_long_name);
  add_sim_scenario(scenarios, "setup.non_latin", open_non_latin);
  add_sim_scenario(scenarios, "setup.joining", open_joining);
  add_sim_scenario(scenarios, "setup.joining.rescan", open_joining_rescan);
  add_sim_scenario(scenarios, "setup.password", open_password);
  add_sim_scenario(scenarios, "setup.password.joining", open_password_joining);
  add_sim_scenario(scenarios, "setup.password.wrong", open_password_wrong);
  add_sim_scenario(scenarios, "setup.unusable", open_unusable);
  add_sim_scenario(scenarios, "setup.unusable.retry", open_unusable_retry);
  add_sim_scenario(scenarios, "setup.5ghz", open_5ghz);
  add_sim_scenario(scenarios, "setup.5ghz.back", open_5ghz_back);
  add_sim_scenario(scenarios, "setup.offline", open_offline);
  add_sim_walk(scenarios, "setup.join", make_join_walk(), [] {
    start_sim_app({.has_saved_network = false});
    advance_sim_app(3'000);
  });
}

}  // namespace sim
