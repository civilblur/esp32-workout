// open_wifi_password: the network's name in the nav bar with "Tillbaka", the password field (its placeholder
// "Lösenord", dots, "Visa" shows the text; no label above it, as iOS), the filled "Anslut" button right under it, and
// the full keyboard (capitals, digits, symbols) in the lower half (F4), its return key "Anslut" too. Both are dimmed
// and inert while the field is empty. The keyboard shows when the screen opens; "Anslut" or a tap outside the field
// hides it, a tap on the field brings it back (owner 2026-12-07).
#include "setup/setup_parts.h"
#include "setup/setup_views.h"
#include "ui_kit/icons.h"

namespace setup {

using copy::CopyId;

void open_wifi_password(const WifiPasswordView& view, std::function<void()> on_back,
                        std::function<void(const std::string& password)> on_join, std::function<void(bool)> on_show,
                        std::function<void(const std::string&)> on_typed) {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  ui_kit::make_nav_bar(screen, parts::as_is(view.network_name), std::move(on_back),
                       ui_kit::to_bilingual(CopyId::back, view.language));

  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  ui_kit::set_edges(column, ui_kit::Gap::under_bar, ui_kit::Gap::between_cards);  // "Anslut" never touches the keyboard
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_t* section = ui_kit::stack(column, ui_kit::Gap::tight);
  // What went wrong with the last try, above the field; neutral, red is for a past leave time only. Not while joining.
  const bool shows_error = view.error && !view.is_joining;
  if (shows_error) {
    lv_obj_t* problem = ui_kit::line(section, ui_kit::Gap::icon_text);
    lv_obj_set_width(problem, LV_PCT(100));
    ui_kit::set_inset_sides(problem, ui_kit::Inset::card);
    ui_kit::icon(problem, ui_kit::kIconError, ui_kit::Role::label, ui_kit::Tone::label);
    ui_kit::text(problem, ui_kit::Role::label, parts::get_primary(*view.error, view.language), ui_kit::Tone::label);
  }
  const std::function<bool(std::string_view)> is_ready =
      view.is_password_ready ? view.is_password_ready : [](std::string_view text) { return !text.empty(); };
  lv_obj_t* field = ui_kit::make_password_field(
      section, view.typed, ui_kit::to_bilingual(CopyId::show_password, view.language),
      ui_kit::to_bilingual(CopyId::hide_password, view.language), view.is_shown, std::move(on_show));
  lv_obj_t* textarea = ui_kit::get_password_field_textarea(field);
  // "Anslut", the button and the keyboard's return key alike: the password as typed.
  const auto join = [on_join = std::move(on_join), textarea] {
    if (on_join) on_join(lv_textarea_get_text(textarea));
  };
  if (view.is_joining) {
    // "Ansluter…" and a spinner where the button was, as tall as it, so nothing under moves.
    lv_obj_t* joining = ui_kit::line(column, ui_kit::Gap::icon_text);
    lv_obj_set_size(joining, LV_PCT(100), ui_kit::size(ui_kit::Size::row));
    lv_obj_set_flex_align(joining, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_kit::make_spinner(joining, ui_kit::SpinnerSize::small);
    ui_kit::text(joining, ui_kit::Role::item, copy::get_copy(CopyId::wifi_joining, view.language.primary),
                 ui_kit::Tone::quiet);
    lv_obj_add_state(textarea, LV_STATE_DISABLED);
  } else {
    // Dimmed and inert while there is no password, as the keyboard's "Anslut".
    lv_obj_t* button = ui_kit::make_button(column, ui_kit::to_bilingual(CopyId::join, view.language),
                                           ui_kit::ButtonStyle::filled, join);
    if (!is_ready(view.typed)) ui_kit::set_button_enabled(button, false);
    struct Readiness {
      lv_obj_t* button;
      std::function<bool(std::string_view)> is_ready;
    };
    auto* readiness = new Readiness{button, is_ready};
    lv_obj_add_event_cb(
        textarea,
        [](lv_event_t* e) {
          auto* r = static_cast<Readiness*>(lv_event_get_user_data(e));
          const bool is_ok = r->is_ready(lv_textarea_get_text(lv_event_get_current_target_obj(e)));
          if (is_ok != lv_obj_has_flag(r->button, LV_OBJ_FLAG_CLICKABLE)) ui_kit::set_button_enabled(r->button, is_ok);
        },
        LV_EVENT_VALUE_CHANGED, readiness);
    lv_obj_add_event_cb(
        textarea, [](lv_event_t* e) { delete static_cast<Readiness*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE,
        readiness);
  }

  ui_kit::ReturnKey join_key{parts::get_primary(CopyId::join, view.language), join,
                              is_ready};
  lv_obj_t* keyboard = ui_kit::make_keyboard(screen, ui_kit::KeyboardMode::full, std::move(join_key), std::move(on_typed));
  if (view.is_joining) lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_CLICKABLE);  // the password is being tried: keys ignored
  ui_kit::set_keyboard_page(keyboard, view.page);
  ui_kit::attach_keyboard(keyboard, field, textarea, !view.is_joining);
  ui_kit::hide_keyboard_on_scroll(keyboard, column);
  lv_screen_load(screen);
}

}  // namespace setup
