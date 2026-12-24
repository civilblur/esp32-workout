// open_wifi_password: the mockup's typing page. The header (back chevron, the network's name as given), the label
// "Password", the 48 px field (dots; SHOW / HIDE inside it, no placeholder), one 22 px line (the refusal in warn under
// a warn-outlined field, or "Joining…" dim while the network answers) and the keyboard pinned to the bottom. The
// keyboard's return key "Join" is the only join: ready only for a password of a valid WPA length.
#include "setup/setup_parts.h"
#include "setup/setup_views.h"

namespace setup {

using copy::CopyId;

void open_wifi_password(const WifiPasswordView& view, std::function<void()> on_back,
                        std::function<void(const std::string& password)> on_join, std::function<void(bool)> on_show,
                        std::function<void(const std::string&)> on_typed) {
  const ui_kit::Page page = parts::make_setup_page(parts::as_is(view.network_name), view.language, std::move(on_back));
  ui_kit::set_header_title_sl_text(page.header);
  lv_obj_t* column = page.column;
  lv_obj_t* screen = page.screen;
  lv_obj_set_scroll_dir(column, LV_DIR_NONE);  // the keyboard stays pinned; the page does not move

  ui_kit::text(column, ui_kit::Role::label, parts::get_primary(CopyId::password, view.language));
  lv_obj_t* field = ui_kit::make_password_field(
      column, view.typed, ui_kit::to_bilingual(CopyId::show_password, view.language),
      ui_kit::to_bilingual(CopyId::hide_password, view.language), view.is_shown, std::move(on_show));
  ui_kit::set_gap_before(field, ui_kit::Gap::tight);
  lv_obj_t* textarea = ui_kit::get_password_field_textarea(field);

  const bool shows_error = view.error && !view.is_joining;
  if (shows_error) {
    ui_kit::set_field_error(field, true);
    lv_obj_t* problem = ui_kit::text(column, ui_kit::Role::body, parts::get_primary(*view.error, view.language),
                                     ui_kit::Tone::warn);
    ui_kit::set_gap_before(problem, ui_kit::Gap::in_group);
  } else if (view.is_joining) {
    lv_obj_t* joining = ui_kit::text(column, ui_kit::Role::body, parts::get_primary(CopyId::wifi_joining, view.language),
                                     ui_kit::Tone::quiet);
    ui_kit::set_gap_before(joining, ui_kit::Gap::in_group);
    lv_obj_add_state(textarea, LV_STATE_DISABLED);
  }

  const std::function<bool(std::string_view)> is_ready =
      view.is_password_ready ? view.is_password_ready : [](std::string_view text) { return !text.empty(); };
  // The return key: the password as typed.
  ui_kit::ReturnKey join_key{parts::get_primary(CopyId::join, view.language),
                             [on_join = std::move(on_join), textarea] {
                               if (on_join) on_join(lv_textarea_get_text(textarea));
                             },
                             is_ready};
  lv_obj_t* keyboard =
      ui_kit::make_keyboard(screen, ui_kit::KeyboardMode::full, std::move(join_key), std::move(on_typed));
  ui_kit::set_keyboard_page(keyboard, view.page);
  ui_kit::pin_keyboard(keyboard, textarea);
  if (view.is_joining) ui_kit::set_keyboard_enabled(keyboard, false);  // the password is being tried: keys ignored
  lv_screen_load(screen);
}

}  // namespace setup
