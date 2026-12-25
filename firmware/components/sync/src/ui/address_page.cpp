// open_address_page: DESIGN-LANGUAGE's "Edit" page for the server address: the field, a line under it for a refused
// save, and the keyboard pinned at the bottom, whose return key SAVE is the only way to finish.
#include <utility>

#include "copy/copy.h"
#include "sync/ui/server_page.h"
#include "ui_kit/widgets.h"

namespace server_sync {
namespace {

using copy::CopyId;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

AddressPage open_address_page(const std::string& text, std::function<void()> on_back,
                              std::function<void(std::string typed)> on_save) {
  const ui_kit::Page made = ui_kit::make_page({get_words(CopyId::server_address_title), {}}, std::move(on_back),
                                              {get_words(CopyId::back), {}});
  AddressPage page{.screen = made.screen};
  lv_obj_set_scroll_dir(made.column, LV_DIR_NONE);  // the keyboard stays pinned; the page does not move
  lv_obj_t* field = ui_kit::make_text_field(made.column, text, {get_words(CopyId::server_address_hint), {}});
  lv_obj_t* textarea = ui_kit::get_text_field_textarea(field);
  page.problem = ui_kit::text(made.column, ui_kit::Role::body, {}, ui_kit::Tone::warn);
  ui_kit::set_gap_before(page.problem, ui_kit::Gap::in_group);
  lv_obj_add_flag(page.problem, LV_OBJ_FLAG_HIDDEN);

  ui_kit::ReturnKey save{get_words(CopyId::save),
                         [textarea, on_save = std::move(on_save)] {
                           if (on_save) on_save(lv_textarea_get_text(textarea));
                         },
                         [](std::string_view typed) { return parse_server_address(typed).has_value(); }};
  lv_obj_t* keyboard = ui_kit::make_keyboard(page.screen, ui_kit::KeyboardMode::full, std::move(save),
                                             [problem = page.problem](const std::string&) {
                                               lv_obj_add_flag(problem, LV_OBJ_FLAG_HIDDEN);
                                             });
  ui_kit::pin_keyboard(keyboard, textarea);
  lv_screen_load(page.screen);
  return page;
}

void show_address_problem(const AddressPage& page, const std::string& words) {
  ui_kit::set_text(page.problem, words);
  lv_obj_remove_flag(page.problem, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace server_sync
