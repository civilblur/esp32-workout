// The UI kit's gallery (English only):
//   ui_kit.type              every type role with sample text, to check the glyphs by eye
//   ui_kit.colors            every colour token
//   ui_kit.lists             nav bar with back, grouped lists with chevron, value and switch rows
//   ui_kit.controls          segmented control, minute and time pickers, switch, the three button styles
//   ui_kit.keyboard_letters  a name field ("Anna") and the full keyboard, letters; keyboard_upper: shift on; keyboard_digits and
//                            keyboard_symbols its other pages (the field empty)
//   ui_kit.tab_bar           the app's five tabs, each selected in turn
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "copy/copy.h"
#include "lvgl.h"
#include "sim_display.h"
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
bool is_same_on_panel(lv_color_t a, lv_color_t b) {
  return (a.red >> 3) == (b.red >> 3) && (a.green >> 2) == (b.green >> 2) && (a.blue >> 3) == (b.blue >> 3);
}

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
  // The title is the label that is not the back's: the last label in the bar.
  lv_obj_t* title = nullptr;
  for (uint32_t index = 0; index < lv_obj_get_child_count(bar); ++index) {
    lv_obj_t* child = lv_obj_get_child(bar, static_cast<int32_t>(index));
    if (!lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING) && lv_obj_check_type(child, &lv_label_class)) title = child;
  }
  if (title == nullptr && lv_obj_get_child_count(bar) > 0) title = lv_obj_get_child(lv_obj_get_child(bar, 1), 0);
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
  add_variant(scenarios, "ui_kit.tab_bar", open_tab_bar_screen);
}

}  // namespace sim
