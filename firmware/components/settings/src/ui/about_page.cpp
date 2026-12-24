// open_about: see settings/ui/settings_page.h.
#include <array>
#include <string_view>
#include <utility>

#include "copy/copy.h"
#include "settings/ui/settings_page.h"

namespace settings::ui {

ui_kit::Page open_about(const std::string& version, std::function<void()> on_back) {
  using copy::CopyId;
  const auto get_text = [](CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); };
  const std::array<std::string_view, 1> values{version};

  const ui_kit::Page page = ui_kit::make_page({get_text(CopyId::about), {}}, std::move(on_back),
                                              {get_text(CopyId::back), {}});
  ui_kit::text(page.column, ui_kit::Role::title, get_text(CopyId::boot_heading));
  lv_obj_t* number = ui_kit::text(page.column, ui_kit::Role::item,
                                  copy::format_copy(CopyId::version_value, copy::Language::en, values));
  ui_kit::set_gap_before(number, ui_kit::Gap::tight);
  ui_kit::paragraph(page.column, ui_kit::Role::body, get_text(CopyId::about_text));
  ui_kit::paragraph(page.column, ui_kit::Role::body, get_text(CopyId::about_device), ui_kit::Tone::quiet);
  lv_screen_load(page.screen);
  return page;
}

}  // namespace settings::ui
