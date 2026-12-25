// The UI kit's gallery (English only):
//   ui_kit.type              every type role with sample text, to check the glyphs by eye
//   ui_kit.colors            every colour token
//   ui_kit.lists             nav bar with back, grouped lists with chevron, value and switch rows
//   ui_kit.controls          segmented control, minute and time pickers, switch, the three button styles
//   ui_kit.keyboard_letters  a name field ("Anna") and the full keyboard, letters; keyboard_upper: shift on; keyboard_digits and
//                            keyboard_symbols its other pages (the field empty)
//   ui_kit.tab_bar           the app's five tabs, each selected in turn
//   ui_kit.layer             a layer with 8 rows over a list
//   ui_kit.confirm           the confirm box
//   ui_kit.session_parts     the session's bar, heat map, progress marks and line, steppers and split button
//   ui_kit.set_menu          the same with the split button's menu open
//   ui_kit.code_entry        code boxes (3 digits and the caret; a wrong code) over the number pad
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "copy/copy.h"
#include "lvgl.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "ui_kit/tokens.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

using copy::CopyId;
using copy::LanguageMode;
using ui_kit::BilingualText;
using ui_kit::to_bilingual;

// A text shown as given (the gallery's own sample words; no copy row).
BilingualText plain(std::string text) { return {std::move(text), {}}; }

const char* get_sample(copy::Language) { return "Next set in 90 s"; }

void add_variant(std::vector<SimScenario>& scenarios, std::string_view name, void (*open)(LanguageMode)) {
  add_sim_scenario(scenarios, name, [open] { open({copy::Language::en, std::nullopt}); });
}

// Every type role, one line each, in the scale's order: label, body, item, button, title, readout (label, button and
// title show upper case; the sample text is given in sentence case).
void open_type_screen(LanguageMode mode) {
  using ui_kit::Role;
  const std::string primary = get_sample(mode.primary);
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* column = ui_kit::stack(screen, ui_kit::Gap::in_group);
  ui_kit::set_inset(column, ui_kit::Inset::screen);
  ui_kit::text(column, Role::label, primary);
  ui_kit::text(column, Role::body, primary);
  ui_kit::text(column, Role::item, primary);
  ui_kit::text(column, Role::button, primary, ui_kit::Tone::accent);
  ui_kit::text(column, Role::title, "Next set");
  ui_kit::text(column, Role::readout, "07:42 1 / 2");
  lv_screen_load(screen);
}

// ---- Checks on a built screen (the outline widgets, plan 3a task 5) ----

std::string to_hex(lv_color_t color) {
  char text[8];
  std::snprintf(text, sizeof text, "#%02X%02X%02X", color.red, color.green, color.blue);
  return text;
}

// The colour the screen draws at (x, y), as the panel's RGB565 keeps it.
lv_color_t pixel_at(lv_obj_t* screen, int32_t x, int32_t y) {
  lv_draw_buf_t* snapshot = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB565);
  lv_color_t result{};
  if (snapshot != nullptr) {
    const auto* row = reinterpret_cast<const uint16_t*>(snapshot->data + static_cast<size_t>(y) * snapshot->header.stride);
    const uint16_t pixel = row[x];
    result = lv_color_make(static_cast<uint8_t>(((pixel >> 11) & 0x1F) * 255 / 31),
                           static_cast<uint8_t>(((pixel >> 5) & 0x3F) * 255 / 63),
                           static_cast<uint8_t>((pixel & 0x1F) * 255 / 31));
    lv_draw_buf_destroy(snapshot);
  }
  return result;
}

// Both colours as RGB565 keeps them.
void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("ui_kit: " + what);
}

void expect_colour(lv_color_t actual, lv_color_t wanted, const std::string& what) {
  expect(lv_color_eq(actual, wanted), what + " is " + to_hex(actual) + ", not " + to_hex(wanted));
}

// A full-width row for side-by-side content.
lv_obj_t* make_row(lv_obj_t* parent) {
  lv_obj_t* row = ui_kit::line(parent, ui_kit::Gap::in_line);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return row;
}

void open_colors_screen(LanguageMode) {
  struct Swatch {
    const char* name;
    lv_color_t color;
  };
  const Swatch swatches[] = {
      {"Background", ui_kit::kColorBackground},       {"Label", ui_kit::kColorLabel},
      {"SecondaryLabel", ui_kit::kColorSecondaryLabel}, {"Separator", ui_kit::kColorSeparator},
      {"Accent", ui_kit::kColorAccent},               {"AccentText", ui_kit::kColorAccentText},
      {"AccentFill", ui_kit::kColorAccentFill},       {"Warn", ui_kit::kColorWarn},
      {"Off", ui_kit::kColorOff},
  };
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* grid = ui_kit::wrap(ui_kit::make_scroll_column(screen), ui_kit::Gap::in_line);
  for (const Swatch& swatch : swatches) {
    lv_obj_t* cell = make_row(grid);
    lv_obj_set_width(cell, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* chip = lv_obj_create(cell);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, 32, 32);
    lv_obj_set_style_radius(chip, ui_kit::kSmallRadius, 0);
    lv_obj_set_style_bg_color(chip, swatch.color, 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip, ui_kit::kColorSeparator, 0);
    char hex[8];
    std::snprintf(hex, sizeof hex, "#%02X%02X%02X", swatch.color.red, swatch.color.green, swatch.color.blue);
    lv_obj_t* name = ui_kit::stack(cell, ui_kit::Gap::paragraph);
    lv_obj_set_width(name, LV_SIZE_CONTENT);
    ui_kit::text(name, ui_kit::Role::label, swatch.name, ui_kit::Tone::label);
    ui_kit::text(name, ui_kit::Role::label, hex, ui_kit::Tone::label);
  }
  lv_screen_load(screen);
}

// A row has no side inset: its title starts at x 20 and its chevron ends at x 459; a 1 px separator line under it
// spans x 20..459; the list has no card fill, radius or clip.
void check_list_row(lv_obj_t* screen, lv_obj_t* list, lv_obj_t* row) {
  lv_obj_update_layout(screen);
  lv_area_t title_area, chevron_area, row_area;
  lv_obj_get_coords(lv_obj_get_child(lv_obj_get_child(row, 0), 0), &title_area);
  lv_obj_get_coords(lv_obj_get_child(row, static_cast<int32_t>(lv_obj_get_child_count(row)) - 1), &chevron_area);
  lv_obj_get_coords(row, &row_area);
  expect(title_area.x1 == 20, "a list row's title starts at x " + std::to_string(title_area.x1) + ", not 20");
  expect(chevron_area.x2 == 459, "a list row's chevron ends at x " + std::to_string(chevron_area.x2) + ", not 459");
  expect(lv_obj_get_style_radius(list, LV_PART_MAIN) == 0 && !lv_obj_get_style_clip_corner(list, LV_PART_MAIN) &&
             lv_obj_get_style_bg_opa(list, LV_PART_MAIN) == LV_OPA_TRANSP,
         "the grouped list is a card (fill, radius or clip)");
  expect(row_area.y2 - row_area.y1 + 1 >= 56, "a list row is under 56 px");
  for (const int32_t x : {20, 100, 459}) {
    expect(is_same_on_panel(pixel_at(screen, x, row_area.y2), ui_kit::kColorSeparator),
           "the line under a row at x " + std::to_string(x) + " is " + to_hex(pixel_at(screen, x, row_area.y2)) +
               ", not the separator");
  }
  expect(is_same_on_panel(pixel_at(screen, 19, row_area.y2), ui_kit::kColorBackground) &&
             is_same_on_panel(pixel_at(screen, 460, row_area.y2), ui_kit::kColorBackground),
         "the line under a row sticks out of x 20..459");
}

// A titled header with a back: 56 px tall, the title (Role::item) starts at x 60, a separator line under it.
void check_header(lv_obj_t* screen) {
  lv_obj_update_layout(screen);
  lv_obj_t* bar = lv_obj_get_child(screen, 0);
  lv_area_t bar_area, title_area;
  lv_obj_get_coords(bar, &bar_area);
  expect(lv_area_get_height(&bar_area) == 56, "the header is not 56 px tall");
  // The title is the bar's second child (after the back target), a make_bilingual_label: its first line.
  lv_obj_t* title =
      lv_obj_get_child_count(bar) > 1 ? lv_obj_get_child(lv_obj_get_child(bar, 1), 0) : nullptr;
  expect(title != nullptr, "the header has no title label");
  if (title == nullptr) return;
  lv_obj_get_coords(title, &title_area);
  expect(title_area.x1 == 60, "the header title starts at x " + std::to_string(title_area.x1) + ", not 60");
  expect(is_same_on_panel(pixel_at(screen, 240, bar_area.y2), ui_kit::kColorSeparator),
         "no separator line under the header");
}

void open_lists_screen(LanguageMode mode) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  ui_kit::make_nav_bar(screen, plain("Settings"), [] {}, to_bilingual(CopyId::back, mode));
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_flex_grow(column, 1);

  lv_obj_t* schedule = ui_kit::make_grouped_list(column);
  ui_kit::add_list_row(schedule, plain("Weekly plan"), "", true, [] {});
  lv_obj_t* rest_row = ui_kit::add_list_row(schedule, plain("Rest time"), "90 s", true, [] {});

  ui_kit::make_section_header(column, plain("Display"));
  lv_obj_t* display = ui_kit::make_grouped_list(column);
  ui_kit::add_switch_row(display, plain("Auto dim"), true, {});
  ui_kit::add_switch_row(display, plain("Night shift"), false, {});
  lv_screen_load(screen);
  check_list_row(screen, schedule, rest_row);
  check_header(screen);
}

// The three button styles and a disabled primary one, a refused field and the scroll column's thumb.
void check_controls(lv_obj_t* screen, lv_obj_t* column, lv_obj_t* primary, lv_obj_t* disabled, lv_obj_t* refused) {
  lv_obj_update_layout(screen);
  expect(lv_obj_get_height(primary) == 48, "a primary button is " + std::to_string(lv_obj_get_height(primary)) +
                                                " px tall, not 48");
  expect(lv_obj_get_style_border_width(primary, LV_PART_MAIN) == 1, "a primary button's outline is not 1 px");
  expect_colour(lv_obj_get_style_border_color(primary, LV_PART_MAIN), ui_kit::kColorAccent,
                "a primary button's outline");
  expect_colour(lv_obj_get_style_bg_color(primary, LV_PART_MAIN), ui_kit::kColorAccentFill,
                "a primary button's fill");
  expect(lv_obj_get_style_radius(primary, LV_PART_MAIN) == 0, "a primary button has a radius");
  // The disabled primary button (the carried finding): its words are the dim colour and not the colour behind them.
  lv_obj_t* words = lv_obj_get_child(lv_obj_get_child(disabled, 0), 0);
  const lv_color_t text = lv_obj_get_style_text_color(words, LV_PART_MAIN);
  expect_colour(text, ui_kit::kColorSecondaryLabel, "a disabled primary button's text");
  expect(!lv_color_eq(text, lv_obj_get_style_bg_color(disabled, LV_PART_MAIN)),
         "a disabled primary button's text has its fill's colour");
  expect(!lv_color_eq(text, ui_kit::kColorOff), "a disabled primary button's text has the outline's colour");
  expect_colour(lv_obj_get_style_border_color(disabled, LV_PART_MAIN), ui_kit::kColorOff,
                "a disabled primary button's outline");
  expect(!lv_obj_has_flag(disabled, LV_OBJ_FLAG_CLICKABLE), "a disabled button is clickable");
  expect_colour(lv_obj_get_style_border_color(refused, LV_PART_MAIN), ui_kit::kColorWarn, "a refused field's outline");
  expect(lv_obj_get_style_border_width(refused, LV_PART_MAIN) == 1, "a field's outline is not 1 px");
  expect(lv_obj_get_height(refused) == 48, "a field is not 48 px tall");
  expect(lv_obj_get_style_width(column, LV_PART_SCROLLBAR) == 2, "the scroll thumb is not 2 px wide");
  expect(lv_obj_get_style_pad_right(column, LV_PART_SCROLLBAR) == 8, "the scroll thumb is not 8 px from the edge");
  expect(lv_obj_get_scrollbar_mode(column) == LV_SCROLLBAR_MODE_AUTO, "the scroll column's scrollbar is not AUTO");
}

void open_controls_screen(LanguageMode mode) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* column = ui_kit::make_scroll_column(screen);

  const std::array<BilingualText, 2> targets{plain("Light"), plain("Dark")};
  ui_kit::make_segmented(column, targets, 0, {});

  lv_obj_t* pickers = make_row(column);
  ui_kit::make_minute_picker(pickers, 7, 60);
  ui_kit::make_time_picker(pickers, 7 * 60 + 45);

  lv_obj_t* switches = ui_kit::make_grouped_list(column);
  ui_kit::add_switch_row(switches, plain("Auto dim"), true, {});

  lv_obj_t* field = ui_kit::make_text_field(column, "Anna", plain("Name"));
  ui_kit::set_field_error(field, true);

  lv_obj_t* buttons = make_row(column);
  lv_obj_t* primary = nullptr;
  const struct {
    CopyId id;
    ui_kit::ButtonStyle style;
  } kinds[] = {{CopyId::done, ui_kit::ButtonStyle::filled},
               {CopyId::back, ui_kit::ButtonStyle::plain},
               {CopyId::reset, ui_kit::ButtonStyle::destructive}};
  for (const auto& kind : kinds) {
    lv_obj_t* button = ui_kit::make_button(buttons, to_bilingual(kind.id, mode), kind.style, [] {});
    lv_obj_set_flex_grow(button, 1);
    if (primary == nullptr) primary = button;
  }
  lv_obj_t* disabled = ui_kit::make_button(column, plain("Join"), ui_kit::ButtonStyle::filled, [] {});
  ui_kit::set_button_enabled(disabled, false);
  lv_screen_load(screen);
  check_controls(screen, column, primary, disabled, field);
}

// A field at the top with typed text, then the keyboard at the bottom of the screen, attached to the field (which
// focuses it: the cursor): a text field (a name), the return key "Klar".
lv_obj_t* make_typing_screen(LanguageMode mode, std::string_view typed, ui_kit::KeyboardPage page) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_t* field = ui_kit::make_text_field(column, typed, to_bilingual(CopyId::name, mode));
  lv_obj_t* textarea = ui_kit::get_text_field_textarea(field);
  ui_kit::ReturnKey return_key{std::string(copy::get_copy(CopyId::done, mode.primary)), [] {}};
  lv_obj_t* keyboard = ui_kit::make_keyboard(screen, ui_kit::KeyboardMode::full, std::move(return_key));
  ui_kit::set_keyboard_page(keyboard, page);
  ui_kit::attach_keyboard(keyboard, field, textarea, true);
  return screen;
}

void open_full_keyboard_screen(LanguageMode mode, ui_kit::KeyboardPage page) {
  lv_screen_load(make_typing_screen(mode, page == ui_kit::KeyboardPage::digits || page == ui_kit::KeyboardPage::symbols ? "" : "Anna", page));
}

void open_tab_bar_screen(LanguageMode) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(screen, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  std::array<ui_kit::TabItem, 5> tabs;
  const std::array<ui_kit::TabGlyph, 5> glyphs{ui_kit::TabGlyph::home, ui_kit::TabGlyph::routines,
                                               ui_kit::TabGlyph::stats, ui_kit::TabGlyph::music,
                                               ui_kit::TabGlyph::settings};
  const std::array<CopyId, 5> labels{CopyId::tab_home, CopyId::tab_routines, CopyId::tab_stats, CopyId::tab_music,
                                     CopyId::tab_settings};
  for (size_t index = 0; index < tabs.size(); ++index) {
    tabs[index].label.primary = std::string(copy::get_copy(labels[index], copy::Language::en));
    tabs[index].glyph = glyphs[index];
    tabs[index].on_tap = [] {};
  }
  ui_kit::make_tab_bar(screen, tabs, 1);
  ui_kit::make_tab_bar(screen, tabs, 4);
  ui_kit::make_tab_bar(screen, tabs, 0);
  lv_screen_load(screen);
}

// ---- Layers, the confirm box and the session's parts (plan 3b task 7). Each is used with the simulator's finger. ----

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

lv_obj_t* get_child(lv_obj_t* obj, int32_t index) { return lv_obj_get_child(obj, index); }
lv_obj_t* get_last_child(lv_obj_t* obj) { return lv_obj_get_child(obj, -1); }

void expect_px(int32_t actual, int32_t wanted, const std::string& what) {
  expect(actual == wanted, what + " is " + std::to_string(actual) + ", not " + std::to_string(wanted));
}

void expect_pixel(lv_obj_t* screen, int32_t x, int32_t y, lv_color_t wanted, const std::string& what) {
  const lv_color_t actual = pixel_at(screen, x, y);
  expect(is_same_on_panel(actual, wanted), what + " (" + std::to_string(x) + ", " + std::to_string(y) + ") is " +
                                               to_hex(actual) + ", not " + to_hex(wanted));
}

void use_finger(const SimStep& step) { run_sim_walk(std::span<const SimStep>(&step, 1)); }

void tap_at(int32_t x, int32_t y) {
  SimStep step;
  step.tap_at = {{x, y}};
  use_finger(step);
}

void tap_centre(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  tap_at((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
}

// The finger goes down on obj and stays; release() lifts it.
void hold(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  const int32_t x = (area.x1 + area.x2) / 2;
  const int32_t y = (area.y1 + area.y2) / 2;
  SimStep step;
  step.drag = {{x, y, x, y}};
  step.is_held = true;
  use_finger(step);
}

void release() {
  SimStep step;
  step.is_release = true;
  use_finger(step);
}

lv_obj_t* make_back_screen() {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* list = ui_kit::make_grouped_list(ui_kit::make_scroll_column(screen));
  for (int32_t index = 0; index < 8; ++index) {
    ui_kit::add_list_row(list, plain("Weekly plan"), "90 s", true, [] {});
  }
  lv_screen_load(screen);
  return screen;
}

void open_layer_screen() {
  lv_obj_t* screen = make_back_screen();
  static int32_t closed = 0;
  const auto open = [screen] {
    ui_kit::Layer layer = ui_kit::open_layer(screen, "Choose routine", [] { ++closed; });
    lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
    for (const char* name : {"Routine A", "Routine B", "Push", "Pull", "Legs", "Upper body", "Lower body", "Core"}) {
      ui_kit::add_list_row(list, plain(name), "", false, [] {});
    }
    lv_obj_update_layout(screen);
    return layer;
  };
  ui_kit::Layer layer = open();
  lv_obj_t* root = layer.root;
  lv_obj_t* frame = get_child(root, 0);
  const lv_area_t frame_area = get_area(frame);
  expect_px(frame_area.x1, 12, "the layer frame's x1");
  expect_px(frame_area.x2, 467, "the layer frame's x2");
  expect_px(frame_area.y1, 12, "the layer frame's y1");
  expect_px(frame_area.y2, 467, "the layer frame's y2");
  lv_obj_t* header = get_child(frame, 0);
  const lv_area_t close_area = get_area(get_last_child(header));
  expect_px(lv_area_get_width(&close_area), 56, "the close target's width");
  expect_px(lv_area_get_height(&close_area), 56, "the close target's height");
  expect_px(close_area.x2, 467, "the close target's x2");
  expect_px(get_area(get_child(header, 0)).x1, 28, "the layer title's x1");
  expect_px(get_area(layer.body).y1, 68, "the layer body's y1");
  // RoutineEditAdd.dc.html: a list starts right under the header, whose line is the only one.
  const lv_area_t first_row = get_area(get_child(get_child(layer.body, 0), 0));
  expect_px(first_row.y1, 68, "the first row's y1");
  expect_pixel(screen, 200, first_row.y1, ui_kit::kColorBackground, "a second line under the header");
  // The row's line and pressed fill span the frame; its words stand 16 px inside, under the header's title.
  expect_px(first_row.x1, 12, "the layer row's x1");
  expect_px(first_row.x2, 467, "the layer row's x2");
  expect_pixel(screen, 14, first_row.y2, ui_kit::kColorSeparator, "the row's line at the frame's left");
  expect_pixel(screen, 465, first_row.y2, ui_kit::kColorSeparator, "the row's line at the frame's right");
  expect_px(get_area(get_child(get_child(get_child(layer.body, 0), 0), 0)).x1, 28, "the row title's x1");
  expect_pixel(screen, 200, 12, ui_kit::kColorSeparator, "the frame's top line");
  expect_pixel(screen, 12, 200, ui_kit::kColorSeparator, "the frame's left line");
  expect_pixel(screen, 466, 13, ui_kit::kColorBackground, "the cut corner");
  expect_pixel(screen, 467, 27, ui_kit::kColorBackground, "above the cut's right end");
  expect_pixel(screen, 467, 29, ui_kit::kColorSeparator, "the right line under the cut");

  tap_at(4, 240);
  expect(lv_obj_is_valid(root) && !lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN), "a tap outside closed the layer");
  expect(closed == 0, "a tap outside called on_close");
  tap_at(439, 40);
  expect(!lv_obj_is_valid(root), "a tap on the close glyph left the layer open");
  expect_px(closed, 1, "on_close's calls");

  ui_kit::Layer again = open();
  lv_obj_t* second = again.root;
  ui_kit::close_layer(again);
  expect(again.root == nullptr && again.body == nullptr, "close_layer kept its pointers");
  use_finger(SimStep{});  // a pass of the main loop: it is deleted
  expect(!lv_obj_is_valid(second), "close_layer left the layer");

  // A handle of a layer its close glyph closed stays closed, whatever is made at the same address since.
  ui_kit::Layer stale = open();
  tap_at(439, 40);
  ui_kit::Layer newer = open();
  lv_obj_t* newer_root = newer.root;
  ui_kit::close_layer(stale);
  use_finger(SimStep{});
  expect(lv_obj_is_valid(newer_root) && !lv_obj_has_flag(newer_root, LV_OBJ_FLAG_HIDDEN),
         "closing a closed layer's handle closed a newer layer");
}

void open_confirm_screen() {
  lv_obj_t* screen = make_back_screen();
  static int32_t actions = 0;
  static int32_t cancels = 0;
  const auto open = [screen](ui_kit::ButtonStyle style) {
    ui_kit::open_confirm(screen, "End the session? The logged sets are kept.", "End session", style,
                         [] { ++actions; }, [] { ++cancels; });
    lv_obj_update_layout(screen);
    return get_last_child(screen);
  };
  lv_obj_t* root = open(ui_kit::ButtonStyle::filled);
  lv_obj_t* frame = get_child(root, 0);
  lv_obj_t* buttons = get_last_child(frame);
  lv_obj_t* cancel = get_child(buttons, 0);
  lv_obj_t* action = get_child(buttons, 1);
  const lv_area_t frame_area = get_area(frame);
  expect_px(frame_area.x1, 479 - frame_area.x2, "the confirm box's left margin");
  expect(std::abs(frame_area.y1 - (479 - frame_area.y2)) <= 1, "the confirm box is not centred down");
  expect_px(get_area(cancel).y1, get_area(action).y1, "the action's top (beside CANCEL)");
  expect(get_area(cancel).x2 < get_area(action).x1, "CANCEL is not left of the action");

  hold(action);
  expect_colour(lv_obj_get_style_bg_color(action, LV_PART_MAIN), ui_kit::kColorAccent, "a pressed filled button");
  expect_colour(lv_obj_get_style_text_color(get_child(get_child(action, 0), 0), LV_PART_MAIN),
                ui_kit::kColorBackground, "a pressed filled button's words");
  ui_kit::set_button_enabled(action, true);  // the screen updates under a held finger
  expect_colour(lv_obj_get_style_text_color(get_child(get_child(action, 0), 0), LV_PART_MAIN),
                ui_kit::kColorBackground, "a held filled button's words after an update");
  ui_kit::set_button_enabled(action, false);
  expect_colour(lv_obj_get_style_border_color(action, LV_PART_MAIN), ui_kit::kColorOff,
                "a button disabled under the finger");
  expect_colour(lv_obj_get_style_text_color(get_child(get_child(action, 0), 0), LV_PART_MAIN),
                ui_kit::kColorSecondaryLabel, "a disabled held button's words");
  release();
  expect(lv_obj_is_valid(root) && actions == 0, "a button disabled under the finger still acted");
  ui_kit::set_button_enabled(action, true);
  hold(action);
  release();
  expect(!lv_obj_is_valid(root), "the action left the box open");
  expect_px(actions, 1, "on_action's calls");

  root = open(ui_kit::ButtonStyle::filled);
  action = get_child(get_last_child(get_child(root, 0)), 1);
  cancel = get_child(get_last_child(get_child(root, 0)), 0);
  hold(cancel);
  expect_colour(lv_obj_get_style_bg_color(cancel, LV_PART_MAIN), ui_kit::kColorAccentFill, "a pressed plain button");
  expect_colour(lv_obj_get_style_text_color(get_child(get_child(action, 0), 0), LV_PART_MAIN),
                ui_kit::kColorAccentText, "a released filled button's words");
  release();
  expect(!lv_obj_is_valid(root), "CANCEL left the box open");
  expect_px(cancels, 1, "on_cancel's calls");
  tap_at(4, 4);
  open(ui_kit::ButtonStyle::destructive);
}

ui_kit::HeatMapSpec get_sample_heat_map() {
  // The HOME mockup's 16 weeks: each week's trained days, Monday first; the last is this week (today: Wednesday).
  constexpr std::array<std::string_view, 16> kWeeks{"03",  "14",  "03", "3",  "15", "03", "14", "024",
                                                    "25",  "",    "14", "03", "15", "03", "14", "0"};
  struct Month {
    const char* label;
    size_t week_count;
  };
  constexpr std::array<Month, 4> kMonths{{{"Sep", 4}, {"Oct", 4}, {"Nov", 5}, {"Dec", 3}}};
  ui_kit::HeatMapSpec spec;
  spec.row_labels = {"M", "", "W", "", "F", "", ""};
  size_t week = 0;
  for (const Month& month : kMonths) {
    ui_kit::HeatGroup group{month.label, {}};
    for (size_t index = 0; index < month.week_count; ++index, ++week) {
      const bool is_current = week + 1 == kWeeks.size();
      ui_kit::HeatColumn column{{}, kWeeks[week].size() >= 2};
      for (size_t day = 0; day < column.cells.size(); ++day) {
        const bool is_trained = kWeeks[week].find(static_cast<char>('0' + day)) != std::string_view::npos;
        column.cells[day] = is_trained                 ? (is_current ? ui_kit::HeatCell::current : ui_kit::HeatCell::past)
                            : (is_current && day > 2) ? ui_kit::HeatCell::future
                                                      : ui_kit::HeatCell::empty;
      }
      group.columns.push_back(column);
    }
    spec.groups.push_back(std::move(group));
  }
  return spec;
}

// The heat map's geometry, by its pixels: a 24 px label column and 8 px, then 10 px squares 4 px apart under 20 px of
// month labels, 24 px between months, a fulfilled week's line 4 px under its column.
void check_heat_map(lv_obj_t* screen, lv_obj_t* map) {
  const lv_area_t area = get_area(map);
  expect_px(lv_area_get_height(&area), 120, "the heat map's height");
  expect_px(lv_area_get_width(&area), 312, "the heat map's width");
  const bool is_dark = ui_kit::get_appearance() == ui_kit::Appearance::dark;
  // In light the blends are greys, and must stay grey on the panel: RGB565's six green bits to match its five red.
  const auto blend = [is_dark](int32_t percent) {
    lv_color_t color =
        lv_color_mix(ui_kit::kColorLabel, ui_kit::kColorBackground, static_cast<uint8_t>(percent * 255 / 100));
    if (!is_dark) {
      const int32_t green = ((color.red >> 3) * 63 + 15) / 31;
      color.green = static_cast<uint8_t>((green << 2) | (green >> 4));
    }
    return color;
  };
  const lv_color_t past = blend(is_dark ? 50 : 78);
  const lv_color_t empty = blend(is_dark ? 12 : 8);
  const int32_t x = area.x1 + 32;
  const int32_t y = area.y1 + 20;
  // The first week: Monday trained, Tuesday not.
  expect_pixel(screen, x, y, past, "a past day's top left");
  expect_pixel(screen, x + 9, y + 9, past, "a past day's bottom right");
  expect_pixel(screen, x + 10, y, ui_kit::kColorBackground, "right of a square");
  expect_pixel(screen, x, y + 10, ui_kit::kColorBackground, "under a square");
  expect_pixel(screen, x, y + 14, empty, "an empty day");
  if (!is_dark) {
    const lv_color_t shown = pixel_at(screen, x, y + 14);
    expect(std::abs(shown.red - shown.green) <= 2, "an empty day is tinted: " + to_hex(shown));
  }
  expect_pixel(screen, x + 14, y + 14, past, "the next week's Tuesday");
  // The second month's first week starts 24 px after the first month's last column (x + 3 * 14 + 10).
  const int32_t second = x + 3 * 14 + 10 + 24;
  expect_pixel(screen, second - 1, y + 14, ui_kit::kColorBackground, "before the second month");
  expect_pixel(screen, second, y + 14, past, "the second month's first Tuesday");
  // The fulfilled first week's line, 4 px under its Sunday (which ends at y + 93).
  expect_pixel(screen, x, y + 97, ui_kit::kColorBackground, "above a fulfilled week's line");
  expect_pixel(screen, x, y + 98, ui_kit::kColorAccent, "a fulfilled week's line");
  expect_pixel(screen, x + 9, y + 99, ui_kit::kColorAccent, "a fulfilled week's line end");
  expect_pixel(screen, x + 3 * 14, y + 98, ui_kit::kColorBackground, "under an unfulfilled week");
  const int32_t last = area.x2 - 9;  // this week
  expect_pixel(screen, last, y, ui_kit::kColorAccent, "this week's trained day");
  expect_pixel(screen, last, y + 14, empty, "this week's empty day");
  expect_pixel(screen, last, y + 3 * 14, ui_kit::kColorBackground, "a future day");
}

lv_obj_t* session_split = nullptr;
void check_menu_lifetimes(lv_obj_t* screen, lv_obj_t* column);

void open_session_parts_screen() {
  using ui_kit::MarkTone;
  static int32_t more = 0;
  static int32_t mains = 0;
  static int32_t menus = 0;
  static int32_t closes = 0;
  static int32_t undos = 0;
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* bar = ui_kit::make_nav_bar(screen, {}, [] {}, to_bilingual(CopyId::tab_home, {copy::Language::en, {}}),
                                       ui_kit::Size::session_bar);
  const std::array<BilingualText, 2> variants{plain("B1"), plain("B2")};
  static int32_t variant = 0;
  lv_obj_t* tags = ui_kit::make_segmented(bar, variants, 0, [](int32_t index) { variant = index; }, {}, true);
  ui_kit::place_in_bar(tags, ui_kit::BarPlace::end);

  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_t* map = ui_kit::make_heat_map(column, get_sample_heat_map());
  const std::array<MarkTone, 3> tones{MarkTone::done, MarkTone::next, MarkTone::open};
  lv_obj_t* marks = ui_kit::line(column, ui_kit::Gap::columns);
  lv_obj_t* large = ui_kit::make_progress_marks(marks, tones, true);
  lv_obj_t* small = ui_kit::make_progress_marks(marks, tones, false);
  lv_obj_t* progress = ui_kit::make_progress_line(column);
  ui_kit::set_progress_line(progress, 400);

  const auto make_row_stepper = [](lv_obj_t* parent, const char* label, ui_kit::StepperSpec spec) {
    lv_obj_t* row = ui_kit::line(parent, ui_kit::Gap::in_line);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_t* words = ui_kit::text(row, ui_kit::Role::label, label);
    lv_obj_set_flex_grow(words, 1);
    return ui_kit::make_stepper(row, spec);
  };
  lv_obj_t* form = ui_kit::stack(column, ui_kit::Gap::tight);
  static int32_t less = 0;
  lv_obj_t* weight = make_row_stepper(form, "Weight", {.value = "8", .unit = "kg", .on_less = [] { ++less; },
                                                       .on_more = [] { ++more; }});
  lv_obj_t* reps = make_row_stepper(form, "Reps", {.value = "10", .unit = "", .on_less = [] {}, .on_more = [] {}});

  lv_obj_t*& split = session_split;
  static const auto open_set_menu = [] {
    ++menus;
    const std::array<ui_kit::MenuItem, 2> items{
        ui_kit::MenuItem{.text = "Undo set 1", .detail = "8 kg × 10", .icon = ui_kit::kIconRemove,
                         .on_tap = [] { ++undos; }},
        ui_kit::MenuItem{.text = "Undo set 2", .detail = "", .is_enabled = false, .on_tap = [] { ++undos; }}};
    ui_kit::update_split_button(session_split, "Log set 2", true, true);
    ui_kit::open_menu(session_split, items, [] {
      ++closes;
      ui_kit::update_split_button(session_split, "Log set 2", true, false);
    });
  };
  split = ui_kit::make_split_button(column, "Log set 2", [] { ++mains; }, [] { open_set_menu(); });
  lv_screen_load(screen);
  ui_kit::settle_layout(screen);

  const lv_area_t bar_area = get_area(bar);
  const lv_area_t tags_area = get_area(tags);
  expect_px(lv_area_get_height(&bar_area), 48, "the session bar's height");
  expect_px(tags_area.x2, 459, "the variant tags' x2");
  expect(lv_area_get_width(&tags_area) <= 120,
         "content-width tags are " + std::to_string(lv_area_get_width(&tags_area)) + " px wide");

  check_heat_map(screen, map);

  // The variants' segments are 42 px tall and touched over 48.
  const lv_area_t second = get_area(get_child(tags, 1));
  tap_at(second.x1 + 8, second.y2 + 3);
  expect_px(variant, 1, "the variant after a tap 3 px under the second");
  const lv_area_t first = get_area(get_child(tags, 0));
  tap_at(first.x1 + 8, first.y1 - 2);
  expect_px(variant, 0, "the variant after a tap 2 px over the first");

  const lv_area_t large_area = get_area(large);
  const lv_area_t small_area = get_area(small);
  expect_px(lv_area_get_width(&large_area), 3 * 20 + 2 * 4, "the large marks' width");
  expect_px(lv_area_get_height(&large_area), 4, "the large marks' height");
  expect_px(lv_area_get_width(&small_area), 3 * 14 + 2 * 3, "the small marks' width");
  expect_px(lv_area_get_height(&small_area), 3, "the small marks' height");
  expect_pixel(screen, large_area.x1, large_area.y1, ui_kit::kColorLabel, "a done mark");
  expect_pixel(screen, large_area.x1 + 24, large_area.y1, ui_kit::kColorAccent, "the next mark");
  expect_pixel(screen, large_area.x1 + 48, large_area.y1, ui_kit::kColorOff, "an open mark");
  const std::array<MarkTone, 3> done{MarkTone::done, MarkTone::done, MarkTone::next};
  ui_kit::update_progress_marks(small, done);
  expect_pixel(screen, small_area.x1 + 2 * 17, small_area.y1, ui_kit::kColorAccent, "an updated mark");

  const lv_area_t line_area = get_area(progress);
  const int32_t filled = lv_area_get_width(&line_area) * 400 / 1000;
  expect_px(lv_area_get_height(&line_area), 3, "the progress line's height");
  expect_pixel(screen, line_area.x1 + filled - 1, line_area.y1, ui_kit::kColorAccent, "the progress fill's end");
  expect_pixel(screen, line_area.x1 + filled, line_area.y1, ui_kit::kColorOff, "the progress track");

  // Steppers: child 0 is -, 1 the value, 2 +.
  for (const int32_t index : {0, 2}) {
    const lv_area_t top = get_area(get_child(weight, index));
    const lv_area_t bottom = get_area(get_child(reps, index));
    expect_px(lv_area_get_width(&top), 44, "a stepper button's width");
    expect_px(lv_area_get_height(&top), 44, "a stepper button's height");
    expect_px(bottom.x1, top.x1, "the lower stepper's button x1");
  }
  expect_px(lv_obj_get_width(get_child(weight, 1)), 64, "the stepper value's width");
  lv_obj_t* plus = get_child(weight, 2);
  tap_centre(plus);
  expect_px(more, 1, "a tap's steps");
  SimStep long_press;  // 700 ms held, 300 ms moving nowhere, 150 ms still: about 1150 ms
  const lv_area_t plus_area = get_area(plus);
  long_press.drag = {{plus_area.x1 + 22, plus_area.y1 + 22, plus_area.x1 + 22, plus_area.y1 + 22}};
  long_press.is_long_press = true;
  use_finger(long_press);
  expect(more - 1 >= 5 && more - 1 <= 7, "a long press stepped " + std::to_string(more - 1) + " times, not about 6");
  const int32_t after = more;
  tap_at(4, 470);
  expect_px(more, after, "steps after the release");
  ui_kit::update_stepper(weight, "8", true, false);
  tap_centre(plus);
  expect_px(more, after, "steps of a + that can't");
  expect_colour(lv_obj_get_style_border_color(plus, LV_PART_MAIN), ui_kit::kColorOff, "a disabled stepper's outline");
  expect_colour(lv_obj_get_style_text_color(get_child(plus, 0), LV_PART_MAIN), ui_kit::kColorOff,
                "a disabled stepper's glyph");
  ui_kit::update_stepper(weight, "8", true, true);

  // A 44 px button takes touches over 48 x 48: the four corners of that area, on the - and the +.
  for (const int32_t index : {0, 2}) {
    const lv_area_t drawn = get_area(get_child(weight, index));
    int32_t& count = index == 0 ? less : more;
    const std::array<std::array<int32_t, 2>, 4> corners{{{drawn.x1 - 2, drawn.y1 - 2},
                                                         {drawn.x2 + 2, drawn.y1 - 2},
                                                         {drawn.x1 - 2, drawn.y2 + 2},
                                                         {drawn.x2 + 2, drawn.y2 + 2}}};
    for (const auto& corner : corners) {
      const int32_t before = count;
      tap_at(corner[0], corner[1]);
      expect_px(count - before, 1, "steps from a tap at (" + std::to_string(corner[0]) + ", " +
                                       std::to_string(corner[1]) + ")");
    }
  }

  lv_obj_t* main_part = get_child(split, 0);
  lv_obj_t* chevron = get_last_child(split);
  expect_px(lv_obj_get_height(split), 56, "the split button's height");
  expect_px(lv_obj_get_width(chevron), 56, "the chevron part's width");
  hold(main_part);
  expect_colour(lv_obj_get_style_bg_color(main_part, LV_PART_MAIN), ui_kit::kColorAccent,
                "a pressed split button's main part");
  const lv_area_t main_area = get_area(main_part);
  expect_pixel(screen, main_area.x1 + 8, main_area.y1 + 8, ui_kit::kColorAccent, "a pressed main part's pixel");
  ui_kit::update_split_button(split, "Log set 2", true, false);  // the screen updates under a held finger
  expect_colour(lv_obj_get_style_text_color(get_child(main_part, 0), LV_PART_MAIN), ui_kit::kColorBackground,
                "a held split button's words after an update");
  release();
  expect_px(mains, 1, "on_main's calls");

  tap_centre(chevron);
  expect_px(menus, 1, "on_menu's calls");
  lv_obj_t* catcher = get_last_child(screen);
  lv_obj_t* menu = get_child(catcher, 0);
  const lv_area_t split_area = get_area(split);
  const lv_area_t menu_area = get_area(menu);
  expect_px(split_area.y1 - menu_area.y2 - 1, 8, "the gap between the menu and the button");
  expect_px(menu_area.x1, split_area.x1, "the menu's x1");
  expect_px(menu_area.x2, split_area.x2, "the menu's x2");
  expect_px(lv_obj_get_height(get_child(menu, 0)), 56, "a menu row's height");
  tap_centre(get_child(menu, 1));  // disabled
  expect(lv_obj_is_valid(catcher) && undos == 0, "a disabled menu row took a tap");
  tap_at(4, 60);
  expect(!lv_obj_is_valid(catcher), "a tap outside the menu left it open");
  expect_px(closes, 1, "on_closed's calls after a tap outside");

  tap_centre(chevron);
  catcher = get_last_child(screen);
  tap_centre(main_part);
  expect(!lv_obj_is_valid(catcher), "a tap on the button left the menu open");
  expect_px(mains, 1, "on_main's calls after the tap that only closes");
  expect_px(closes, 2, "on_closed's calls after a tap on the button");

  tap_centre(chevron);
  catcher = get_last_child(screen);
  tap_centre(get_child(get_child(catcher, 0), 0));
  expect(!lv_obj_is_valid(catcher), "a picked row left the menu open");
  expect_px(undos, 1, "the row's calls");
  expect_px(closes, 3, "on_closed's calls after a row");

  ui_kit::update_split_button(split, "Log set 2", false, false);
  tap_centre(main_part);
  expect_px(mains, 1, "on_main's calls on a disabled button");
  expect_colour(lv_obj_get_style_border_color(split, LV_PART_MAIN), ui_kit::kColorOff, "a disabled split's outline");
  expect_colour(lv_obj_get_style_text_color(get_child(main_part, 0), LV_PART_MAIN), ui_kit::kColorSecondaryLabel,
                "a disabled split's words");
  ui_kit::update_split_button(split, "Log set 2", true, false);

  check_menu_lifetimes(screen, column);
}

// A menu and its anchor deleted in every order, with new objects made in between (so freed memory is used again): the
// menu goes with its anchor, and neither touches the other once it is gone.
void check_menu_lifetimes(lv_obj_t* screen, lv_obj_t* column) {
  static int32_t closed = 0;
  static int32_t tapped = 0;
  static lv_obj_t* anchor = nullptr;
  const auto make_anchor = [](lv_obj_t* parent) {
    anchor = ui_kit::make_split_button(parent, "Log set 3", [] {}, [] {});
    lv_obj_update_layout(lv_obj_get_screen(parent));
  };
  // What a rebuilt screen does: the button goes and another is made.
  const auto rebuild = [column] {
    lv_obj_delete(anchor);
    anchor = ui_kit::make_split_button(column, "Log set 4", [] {}, [] {});
  };
  const auto open = [](std::function<void()> on_closed, std::function<void()> on_tap) {
    const std::array<ui_kit::MenuItem, 1> items{
        ui_kit::MenuItem{.text = "Undo set 1", .detail = "", .on_tap = std::move(on_tap)}};
    ui_kit::open_menu(anchor, items, std::move(on_closed));
    lv_obj_update_layout(lv_obj_get_screen(anchor));
    return get_last_child(lv_obj_get_screen(anchor));  // the cover
  };
  const auto expect_gone = [](lv_obj_t* cover, const std::string& what) {
    use_finger(SimStep{});
    expect(!lv_obj_is_valid(cover), "the menu stayed: " + what);
  };

  // The anchor goes while the menu is open: without on_closed (it may hold the button).
  make_anchor(column);
  lv_obj_t* cover = open([] { ++closed; }, [] {});
  rebuild();
  expect_gone(cover, "its anchor was deleted");
  expect_px(closed, 0, "on_closed's calls after the anchor went");

  // A row's tap rebuilds the screen, from on_tap and from on_closed.
  lv_obj_delete(anchor);
  make_anchor(column);
  cover = open([] {}, [rebuild] {
    ++tapped;
    rebuild();
  });
  tap_centre(get_child(get_child(cover, 0), 0));
  expect_gone(cover, "a row's tap rebuilt the screen");
  expect_px(tapped, 1, "the rebuilding row's calls");
  lv_obj_delete(anchor);
  make_anchor(column);
  cover = open(rebuild, [] {});
  tap_centre(get_child(get_child(cover, 0), 0));
  expect_gone(cover, "on_closed rebuilt the screen");

  // The menu closes first, then the anchor goes.
  lv_obj_delete(anchor);
  make_anchor(column);
  cover = open([] {}, [] {});
  tap_at(4, 60);
  expect_gone(cover, "a tap outside");
  rebuild();
  lv_obj_delete(anchor);

  // The whole screen goes with the menu open.
  lv_obj_t* other = ui_kit::make_screen();
  make_anchor(other);
  cover = open([] { ++closed; }, [] {});
  lv_obj_delete(other);
  expect_gone(cover, "its screen was deleted");
  expect_px(closed, 0, "on_closed's calls after the screen went");

  // on_closed deletes the screen at once (the row and its callbacks with it): the row's on_tap still runs, once.
  static lv_obj_t* doomed = nullptr;
  doomed = ui_kit::make_screen();
  lv_screen_load(doomed);
  make_anchor(doomed);
  tapped = 0;
  cover = open(
      [screen] {
        lv_screen_load(screen);
        lv_obj_delete(doomed);
      },
      [] { ++tapped; });
  // Sent, not tapped: the menu of a button at a screen's top is above the screen.
  lv_obj_send_event(get_child(get_child(cover, 0), 0), LV_EVENT_CLICKED, nullptr);
  expect_gone(cover, "on_closed deleted the screen");
  expect_px(tapped, 1, "the calls of a row whose on_closed deleted the screen");

  // Opened from the anchor's own tap (the anchor is handling an event while the menu takes hold of it).
  static lv_obj_t* cover_of_own_tap = nullptr;
  anchor = ui_kit::make_button(column, plain("More"), ui_kit::ButtonStyle::plain,
                               [open] { cover_of_own_tap = open([] {}, [] {}); });
  lv_obj_update_layout(screen);
  tap_centre(anchor);
  expect(cover_of_own_tap != nullptr && lv_obj_is_valid(cover_of_own_tap), "the anchor's own tap opened no menu");
  lv_obj_delete(anchor);
  expect_gone(cover_of_own_tap, "its anchor went after its own tap opened it");
  ui_kit::settle_layout(screen);
}

void open_set_menu_screen() {
  open_session_parts_screen();
  tap_centre(get_last_child(session_split));
}

// ---- Code boxes and the number pad (plan 4 task 10) ----

lv_obj_t* get_pad_key(lv_obj_t* pad, int32_t row, int32_t column) { return get_child(get_child(pad, row), column); }

lv_obj_t* get_code_box(lv_obj_t* boxes, int32_t index) { return get_child(get_child(boxes, index / 3), index % 3); }

// 6 boxes of one width on one row, Size::code_box tall, 8 px apart and 16 before the 4th; digits fills them in turn,
// the caret box after them (not when wrong). Child 0 of a box is its digit, child 1 its caret line.
void check_code_boxes(lv_obj_t* screen, lv_obj_t* boxes, std::string_view digits, bool is_wrong) {
  lv_obj_update_layout(screen);
  const std::string what = std::string(is_wrong ? "wrong " : "") + "code box ";
  const bool is_in_halves = lv_obj_get_child_count(boxes) == 2 &&
                            lv_obj_get_child_count(get_child(boxes, 0)) == 3 &&
                            lv_obj_get_child_count(get_child(boxes, 1)) == 3;
  expect(is_in_halves, what + "count is not two halves of 3");
  if (!is_in_halves) return;
  const lv_area_t first = get_area(get_code_box(boxes, 0));
  // The boxes fill the width between the screen's insets.
  expect_px(first.x1, 20, what + "0's x1");
  expect_px(get_area(get_code_box(boxes, 5)).x2, 459, what + "5's x2");
  for (int32_t index = 0; index < 6; ++index) {
    const std::string name = what + std::to_string(index);
    lv_obj_t* box = get_code_box(boxes, index);
    const lv_area_t area = get_area(box);
    expect_px(area.y1, first.y1, name + "'s y1");
    expect_px(lv_area_get_height(&area), 52, name + "'s height");
    // They share the width: a remainder of the division makes some 1 px wider.
    expect(std::abs(lv_area_get_width(&area) - lv_area_get_width(&first)) <= 1, name + " is not the first's width");
    if (index > 0) {
      expect_px(area.x1 - get_area(get_code_box(boxes, index - 1)).x2 - 1, index == 3 ? 16 : 8, "the gap before " + name);
    }
    const bool is_filled = static_cast<size_t>(index) < digits.size();
    const bool is_caret = !is_wrong && static_cast<size_t>(index) == digits.size();
    const lv_color_t border = is_wrong    ? ui_kit::kColorWarn
                              : is_caret  ? ui_kit::kColorAccent
                              : is_filled ? ui_kit::kColorSecondaryLabel
                                          : ui_kit::kColorSeparator;
    expect_colour(lv_obj_get_style_border_color(box, LV_PART_MAIN), border, name + "'s outline");
    expect_px(lv_obj_get_style_border_width(box, LV_PART_MAIN), 1, name + "'s outline width");
    const std::string shown = lv_label_get_text(get_child(box, 0));
    expect(shown == (is_filled ? std::string(1, digits[static_cast<size_t>(index)]) : std::string()),
           name + " shows \"" + shown + "\"");
    lv_obj_t* caret = get_child(box, 1);
    expect(lv_obj_has_flag(caret, LV_OBJ_FLAG_HIDDEN) != is_caret, name + (is_caret ? " has no caret" : " has a caret"));
    if (!is_caret) continue;
    const lv_area_t line = get_area(caret);
    expect_px(lv_area_get_width(&line), 1, "the caret's width");
    expect_px(lv_area_get_height(&line), 24, "the caret's height");
    expect_px(line.y1 - area.y1, 14, "the caret's top in its box");
    expect(std::abs((line.x1 - area.x1) - (area.x2 - line.x2)) <= 1, "the caret is not centred");
    expect_pixel(screen, line.x1, line.y1, ui_kit::kColorAccent, "the caret's pixel");
  }
}

void open_code_entry_screen() {
  static std::string typed;
  static int32_t deletes = 0;
  typed.clear();
  deletes = 0;
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  ui_kit::make_nav_bar(screen, plain("Pair with the server"), [] {}, to_bilingual(CopyId::back, {copy::Language::en, {}}));
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_t* boxes = ui_kit::make_code_boxes(column, {.digits = "417"});
  lv_obj_t* wrong = ui_kit::make_code_boxes(column, {.digits = "417209", .is_wrong = true});
  lv_obj_t* pad = ui_kit::make_number_pad(column, [](char digit) { typed += digit; }, [] { ++deletes; });
  lv_screen_load(screen);
  ui_kit::settle_layout(screen);

  check_code_boxes(screen, boxes, "417", false);
  check_code_boxes(screen, wrong, "417209", true);
  ui_kit::update_code_boxes(boxes, {.digits = ""});
  check_code_boxes(screen, boxes, "", false);
  ui_kit::update_code_boxes(boxes, {.digits = "41720", .has_caret = false});
  lv_obj_update_layout(screen);
  expect(lv_obj_has_flag(get_child(get_code_box(boxes, 5), 1), LV_OBJ_FLAG_HIDDEN), "a caret without has_caret");
  expect_colour(lv_obj_get_style_border_color(get_code_box(boxes, 5), LV_PART_MAIN), ui_kit::kColorSeparator,
                "the empty box's outline without has_caret");
  ui_kit::update_code_boxes(boxes, {.digits = "417209", .is_wrong = true});
  check_code_boxes(screen, boxes, "417209", true);
  ui_kit::update_code_boxes(boxes, {.digits = "417"});
  check_code_boxes(screen, boxes, "417", false);

  // The pad: 4 rows of 3 cells on one grid, 48 px rows, 8 px apart; the bottom left cell is empty.
  expect_px(static_cast<int32_t>(lv_obj_get_child_count(pad)), 4, "the pad's rows");
  if (lv_obj_get_child_count(pad) != 4) return;
  for (int32_t row = 0; row < 4; ++row) {
    expect_px(static_cast<int32_t>(lv_obj_get_child_count(get_child(pad, row))), 3, "a pad row's cells");
    for (int32_t column_index = 0; column_index < 3; ++column_index) {
      const std::string name = "pad cell " + std::to_string(row) + "/" + std::to_string(column_index);
      const lv_area_t area = get_area(get_pad_key(pad, row, column_index));
      const lv_area_t top = get_area(get_pad_key(pad, 0, column_index));
      expect_px(area.x1, top.x1, name + "'s x1");
      expect_px(area.x2, top.x2, name + "'s x2");
      expect_px(lv_area_get_height(&area), 48, name + "'s height");
      if (row > 0) {
        expect_px(area.y1 - get_area(get_pad_key(pad, row - 1, column_index)).y2 - 1, 8, "the row gap over " + name);
      }
      if (column_index > 0) {
        expect_px(area.x1 - get_area(get_pad_key(pad, row, column_index - 1)).x2 - 1, 8, "the gap left of " + name);
      }
    }
  }
  lv_obj_t* empty = get_pad_key(pad, 3, 0);
  expect(!lv_obj_has_flag(empty, LV_OBJ_FLAG_CLICKABLE) && lv_obj_get_child_count(empty) == 0 &&
             lv_obj_get_style_border_width(empty, LV_PART_MAIN) == 0,
         "the bottom left cell is not empty");

  constexpr std::array<std::array<int32_t, 2>, 10> kDigitCells{
      {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}, {3, 1}}};
  lv_obj_t* seven = get_pad_key(pad, 2, 0);
  lv_obj_t* erase = get_pad_key(pad, 3, 2);
  tap_centre(seven);
  expect(typed == "7", "a tap on 7 typed \"" + typed + "\"");
  typed.clear();
  for (const auto& cell : kDigitCells) tap_centre(get_pad_key(pad, cell[0], cell[1]));
  expect(typed == "1234567890", "the digit keys typed \"" + typed + "\"");
  tap_centre(erase);
  expect_px(deletes, 1, "on_delete's calls");
  tap_centre(empty);
  expect(typed == "1234567890" && deletes == 1, "the empty cell acted");

  hold(seven);
  expect_colour(lv_obj_get_style_bg_color(seven, LV_PART_MAIN), ui_kit::kColorAccentFill, "a pressed key");
  typed.clear();
  ui_kit::set_number_pad_enabled(pad, false);  // under the held finger
  expect(!lv_obj_has_state(seven, LV_STATE_PRESSED), "a key disabled under the finger stays pressed");
  release();
  expect(typed.empty(), "a key disabled under the finger acted");
  tap_centre(seven);
  tap_centre(erase);
  expect(typed.empty() && deletes == 1, "a disabled pad took a tap");
  expect_colour(lv_obj_get_style_border_color(seven, LV_PART_MAIN), ui_kit::kColorOff, "a disabled key's outline");
  expect_colour(lv_obj_get_style_text_color(get_child(seven, 0), LV_PART_MAIN), ui_kit::kColorSecondaryLabel,
                "a disabled key's digit");
  expect_colour(lv_obj_get_style_text_color(get_child(erase, 0), LV_PART_MAIN), ui_kit::kColorSecondaryLabel,
                "a disabled delete key's icon");
  ui_kit::set_number_pad_enabled(pad, true);
  expect_colour(lv_obj_get_style_border_color(seven, LV_PART_MAIN), ui_kit::kColorSeparator, "a key's outline");
  expect_colour(lv_obj_get_style_text_color(get_child(seven, 0), LV_PART_MAIN), ui_kit::kColorLabel, "a key's digit");
  tap_centre(seven);
  expect(typed == "7", "an enabled pad again typed \"" + typed + "\"");
}

}  // namespace

void add_sim_scenarios_ui_kit(std::vector<SimScenario>& scenarios) {
  add_variant(scenarios, "ui_kit.type", open_type_screen);
  add_variant(scenarios, "ui_kit.colors", open_colors_screen);
  add_variant(scenarios, "ui_kit.lists", open_lists_screen);
  add_variant(scenarios, "ui_kit.controls", open_controls_screen);
  add_sim_scenario(scenarios, "ui_kit.keyboard_letters",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::lower); });
  add_sim_scenario(scenarios, "ui_kit.keyboard_upper",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::upper); });
  add_sim_scenario(scenarios, "ui_kit.keyboard_digits",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::digits); });
  add_sim_scenario(scenarios, "ui_kit.keyboard_symbols",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::symbols); });
  add_sim_scenario(scenarios, "ui_kit.text_entry_note", [] {
    ui_kit::TextEntrySpec note;
    note.label = "Note";
    note.text = "Elbows close to the body, lower slowly and stop just above the chest before pressing up again.";
    note.max_bytes = 200;
    note.allows_empty = true;
    note.is_multi_line = true;
    note.return_word = "Done";
    ui_kit::open_text_entry_page(note);
  });
  add_variant(scenarios, "ui_kit.tab_bar", open_tab_bar_screen);
  add_sim_scenario(scenarios, "ui_kit.layer", open_layer_screen);
  add_sim_scenario(scenarios, "ui_kit.confirm", open_confirm_screen);
  add_sim_scenario(scenarios, "ui_kit.session_parts", open_session_parts_screen);
  add_sim_scenario(scenarios, "ui_kit.set_menu", open_set_menu_screen);
  add_sim_scenario(scenarios, "ui_kit.code_entry", open_code_entry_screen);
}

}  // namespace sim
