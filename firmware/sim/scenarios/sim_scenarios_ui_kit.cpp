// The UI kit's gallery (English only):
//   ui_kit.type              every type role with sample text, to check the glyphs by eye
//   ui_kit.colors            every colour token
//   ui_kit.lists             nav bar with back, grouped lists with chevron, value and switch rows
//   ui_kit.controls          segmented control, minute and time pickers, switch, the three button styles
//   ui_kit.keyboard_letters  a search field with "tekn" and the search keyboard
//   ui_kit.keyboard_full     a name field ("Anna") and the full keyboard, shift on; keyboard_digits and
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

// Every type role: the primary language's sample (the secondary's in two-language mode on body), SL's Swedish station
// name beside the smaller ones, then the value roles.
void open_type_screen(LanguageMode mode) {
  using ui_kit::Role;
  const std::string station = "Bench press";
  const std::string primary = get_sample(mode.primary);
  const std::string secondary = mode.secondary ? get_sample(*mode.secondary) : "";
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* column = ui_kit::stack(screen, ui_kit::Gap::paragraph);
  ui_kit::set_inset(column, ui_kit::Inset::screen);
  ui_kit::text(column, Role::caption, primary + " – " + station);
  ui_kit::text(column, Role::body, (secondary.empty() ? primary : secondary) + " – " + station);
  ui_kit::text(column, Role::trip_strip, primary + " – " + station);
  ui_kit::text(column, Role::heading, primary);
  ui_kit::text(column, Role::big_countdown_value, "−10");
  ui_kit::text(column, Role::big_value, "−1:0");
  lv_screen_load(screen);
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
      {"Background", ui_kit::kColorBackground},       {"GroupedBackground", ui_kit::kColorGroupedBackground},
      {"Separator", ui_kit::kColorSeparator},         {"Label", ui_kit::kColorLabel},
      {"SecondaryLabel", ui_kit::kColorSecondaryLabel}, {"TertiaryLabel", ui_kit::kColorTertiaryLabel},
      {"Accent", ui_kit::kColorAccent},               {"Green", ui_kit::kColorGreen},
      {"Red", ui_kit::kColorRed},                     {"Orange", ui_kit::kColorOrange},
      {"Yellow", ui_kit::kColorYellow},               {"Pressed", ui_kit::kColorPressed},
      {"Fill", ui_kit::kColorFill},                   {"SelectedFill", ui_kit::kColorSelectedFill},
      {"Chevron", ui_kit::kColorChevron},             {"Keyboard", ui_kit::kColorKeyboard},
      {"Key", ui_kit::kColorKey},                     {"KeySpecial", ui_kit::kColorKeySpecial},
      {"LineGreen", ui_kit::kLineGreen},              {"LineRed", ui_kit::kLineRed},
      {"LineBlue", ui_kit::kLineBlue},                {"LineBusBlue/Red", ui_kit::kLineBusBlue},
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
    ui_kit::text(name, ui_kit::Role::caption, swatch.name, ui_kit::Tone::label);
    ui_kit::text(name, ui_kit::Role::caption, hex, ui_kit::Tone::label);
  }
  lv_screen_load(screen);
}

void open_lists_screen(LanguageMode mode) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  ui_kit::make_nav_bar(screen, plain("Settings"), [] {}, to_bilingual(CopyId::back, mode));
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_flex_grow(column, 1);

  lv_obj_t* schedule = ui_kit::make_grouped_list(column);
  ui_kit::add_list_row(schedule, plain("Weekly plan"), "", true, [] {});
  ui_kit::add_list_row(schedule, plain("Rest time"), "90 s", true, [] {});

  ui_kit::make_section_header(column, plain("Display"));
  lv_obj_t* display = ui_kit::make_grouped_list(column);
  ui_kit::add_switch_row(display, plain("Auto dim"), true, {});
  ui_kit::add_switch_row(display, plain("Night shift"), false, {});
  lv_screen_load(screen);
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

  lv_obj_t* buttons = make_row(column);
  const struct {
    CopyId id;
    ui_kit::ButtonStyle style;
  } kinds[] = {{CopyId::done, ui_kit::ButtonStyle::filled},
               {CopyId::back, ui_kit::ButtonStyle::plain},
               {CopyId::continue_button, ui_kit::ButtonStyle::destructive}};
  for (const auto& kind : kinds) {
    lv_obj_t* button = ui_kit::make_button(buttons, to_bilingual(kind.id, mode), kind.style, [] {});
    lv_obj_set_flex_grow(button, 1);
  }
  lv_screen_load(screen);
}

// A field at the top with typed text, then the keyboard at the bottom of the screen, attached to the field (which
// focuses it: the cursor). The search keyboard types into a search field, its return key "Sök"; the full keyboard
// into a text field (a name), its return key "Klar".
lv_obj_t* make_typing_screen(LanguageMode mode, std::string_view typed, lv_obj_t** column_out,
                             ui_kit::KeyboardMode keyboard_mode, ui_kit::KeyboardPage page) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  const bool is_search = keyboard_mode == ui_kit::KeyboardMode::search;
  lv_obj_t* field = is_search ? ui_kit::make_search_field(column, typed, to_bilingual(CopyId::search, mode))
                               : ui_kit::make_text_field(column, typed, to_bilingual(CopyId::name, mode));
  lv_obj_t* textarea =
      is_search ? ui_kit::get_search_field_textarea(field) : ui_kit::get_text_field_textarea(field);
  if (column_out != nullptr) *column_out = column;
  ui_kit::ReturnKey return_key{std::string(copy::get_copy(is_search ? CopyId::search : CopyId::done, mode.primary)),
                               [] {}, is_search};
  lv_obj_t* keyboard = ui_kit::make_keyboard(screen, keyboard_mode, std::move(return_key));
  ui_kit::set_keyboard_page(keyboard, page);
  ui_kit::attach_keyboard(keyboard, field, textarea, true);
  return screen;
}

void open_keyboard_letters_screen(LanguageMode mode) {
  lv_obj_t* column = nullptr;
  lv_obj_t* screen =
      make_typing_screen(mode, "tekn", &column, ui_kit::KeyboardMode::search, ui_kit::KeyboardPage::lower);
  lv_obj_t* results = ui_kit::make_grouped_list(column);
  ui_kit::add_list_row(results, plain("Technique drills"), "", true, [] {});
  ui_kit::add_list_row(results, plain("Technique, squat"), "", true, [] {});
  lv_screen_load(screen);
}

void open_full_keyboard_screen(LanguageMode mode, ui_kit::KeyboardPage page) {
  lv_screen_load(make_typing_screen(mode, page == ui_kit::KeyboardPage::upper ? "Anna" : "", nullptr,
                                    ui_kit::KeyboardMode::full, page));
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
  add_variant(scenarios, "ui_kit.keyboard_letters", open_keyboard_letters_screen);
  add_sim_scenario(scenarios, "ui_kit.keyboard_full",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::upper); });
  add_sim_scenario(scenarios, "ui_kit.keyboard_digits",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::digits); });
  add_sim_scenario(scenarios, "ui_kit.keyboard_symbols",
                   [] { open_full_keyboard_screen({copy::Language::en, std::nullopt}, ui_kit::KeyboardPage::symbols); });
  add_variant(scenarios, "ui_kit.tab_bar", open_tab_bar_screen);
}

}  // namespace sim
