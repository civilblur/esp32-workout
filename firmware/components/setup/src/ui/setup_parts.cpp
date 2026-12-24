#include "setup/setup_parts.h"

#include <array>
#include <string_view>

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
                             std::function<void()> on_back) {
  const ui_kit::BilingualText back_label = on_back ? ui_kit::to_bilingual(CopyId::back, mode) : ui_kit::BilingualText{};
  return ui_kit::make_page(title, std::move(on_back), back_label);
}

}  // namespace parts
}  // namespace setup
