#include "setup/setup_parts.h"

#include <array>
#include <string_view>

#include "ui_kit/icons.h"

namespace setup {

namespace parts {

using copy::CopyId;
using copy::Language;

lv_obj_t* make_box(lv_obj_t* parent) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                                                     LV_OBJ_FLAG_CLICK_FOCUSABLE));
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  return box;
}

std::vector<Language> get_languages(const copy::LanguageMode& mode) {
  std::vector<Language> languages{mode.primary};
  if (mode.secondary && *mode.secondary != mode.primary) languages.push_back(*mode.secondary);
  return languages;
}

ui_kit::BilingualText to_bilingual(CopyId id, const copy::LanguageMode& mode, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return ui_kit::to_bilingual(id, mode, values);
}

void add_description(lv_obj_t* row, CopyId id, const copy::LanguageMode& mode) {
  ui_kit::set_row_description(row, copy::get_copy(id, mode.primary));
}

std::string get_primary(CopyId id, const copy::LanguageMode& mode) {
  return std::string(copy::get_copy(id, mode.primary));
}

std::string get_primary(CopyId id, const copy::LanguageMode& mode, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, mode.primary, values);
}

ui_kit::Page make_setup_page(const ui_kit::BilingualText& title, const copy::LanguageMode& mode,
                             std::function<void()> on_back, bool has_footer, const char* title_icon) {
  const ui_kit::BilingualText back_label = on_back ? ui_kit::to_bilingual(CopyId::back, mode) : ui_kit::BilingualText{};
  return ui_kit::make_page(title, std::move(on_back), back_label, has_footer, title_icon);
}

lv_obj_t* make_prompt(lv_obj_t* column, const ui_kit::BilingualText& text) {
  lv_obj_t* prompt = ui_kit::make_paragraph(column, text, ui_kit::Role::body, ui_kit::Tone::quiet);
  lv_obj_set_style_text_align(prompt, LV_TEXT_ALIGN_CENTER, 0);
  return prompt;
}

lv_obj_t* add_main_button(const ui_kit::Page& page, const ui_kit::BilingualText& text, std::function<void()> on_tap) {
  return ui_kit::make_button(page.footer, text, ui_kit::ButtonStyle::filled, std::move(on_tap));
}

static lv_obj_t* make_state_block(lv_obj_t* parent) {
  lv_obj_t* block = ui_kit::stack(parent, ui_kit::Gap::in_group);
  lv_obj_set_flex_grow(block, 1);
  lv_obj_set_flex_align(block, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return block;
}

lv_obj_t* make_message_state(lv_obj_t* parent, const char* icon, const ui_kit::BilingualText& text) {
  lv_obj_t* block = make_state_block(parent);
  lv_obj_t* line = ui_kit::line(block, ui_kit::Gap::icon_text);
  if (icon != nullptr) ui_kit::icon(line, icon, ui_kit::Role::title, ui_kit::Tone::quiet);
  ui_kit::text(line, ui_kit::Role::title, text.primary, ui_kit::Tone::quiet);  // one language at a time
  return block;
}

}  // namespace parts
}  // namespace setup
