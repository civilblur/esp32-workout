// open_ha_page: see home_assistant/ui/ha_page.h. HomeAssistant.dc.html: the form (a plain note at the top when a
// log-out could not erase the saved login, URL with FIND and its line, USER NAME, PASSWORD with the error line, LOG IN
// pinned at the bottom); the two-factor step (the code field, its line, the
// number pad with VERIFY left of the 0); logged in (URL, USER NAME, STATUS, the refused stats' warn line under it,
// LOG OUT pinned at the bottom). Each field
// is a button that opens its typing page (ui_kit::open_text_entry_page).
#include "home_assistant/ui/ha_page.h"

#include <string>
#include <utility>

#include "copy/copy.h"
#include "ui_kit/widgets.h"

namespace home_assistant {
namespace {

using copy::CopyId;
using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// The form shows dots for a typed password, never the password or its length.
constexpr std::string_view kPasswordDots = "••••••••";

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// A field takes no tap while a login is on its way; it keeps its look.
void set_field_enabled(lv_obj_t* field, bool is_enabled) {
  if (is_enabled) {
    lv_obj_remove_state(field, LV_STATE_DISABLED);
  } else {
    lv_obj_add_state(field, LV_STATE_DISABLED);
  }
}

void set_field_text(lv_obj_t* field, std::string_view text) {
  lv_obj_t* textarea = ui_kit::get_text_field_textarea(field);
  if (std::string_view(lv_textarea_get_text(textarea)) != text) lv_textarea_set_text(textarea, std::string(text).c_str());
}

// A label, and under it (Gap::tight) what it names.
void add_label(lv_obj_t* column, CopyId label) { ui_kit::text(column, Role::label, get_words(label)); }

lv_obj_t* add_line(lv_obj_t* column) {
  lv_obj_t* line = ui_kit::text(column, Role::body, {}, Tone::quiet);
  ui_kit::set_gap_before(line, Gap::tight);
  return line;
}

// The pinned foot under the column: the screen's last child, 16 px above the screen's bottom.
lv_obj_t* add_foot(lv_obj_t* screen) {
  lv_obj_t* foot = ui_kit::stack(screen, Gap::paragraph);
  ui_kit::set_inset_sides(foot, ui_kit::Inset::screen);
  ui_kit::set_edges(foot, Gap::paragraph, Gap::between_cards);
  return foot;
}

void build_form(HaPage& page, const ui_kit::Page& made, const HaPageCallbacks& callbacks) {
  lv_obj_t* column = made.column;
  page.note = ui_kit::text(column, Role::body, {});
  add_label(column, CopyId::ha_url);
  lv_obj_t* url_row = ui_kit::line(column, Gap::in_line);
  lv_obj_set_width(url_row, LV_PCT(100));
  ui_kit::set_gap_before(url_row, Gap::tight);
  page.url = ui_kit::make_text_field(url_row, {}, {}, callbacks.on_url);
  lv_obj_set_width(page.url, 0);
  lv_obj_set_flex_grow(page.url, 1);
  page.find = ui_kit::make_button(url_row, {get_words(CopyId::ha_find), {}}, ui_kit::ButtonStyle::plain,
                                  callbacks.on_find, nullptr, true);
  page.url_line = add_line(column);

  add_label(column, CopyId::ha_user_name);
  page.username = ui_kit::make_text_field(column, {}, {}, callbacks.on_username);
  ui_kit::set_gap_before(page.username, Gap::tight);

  add_label(column, CopyId::password);
  page.password = ui_kit::make_text_field(column, {}, {}, callbacks.on_password);
  ui_kit::set_gap_before(page.password, Gap::tight);
  page.error = add_line(column);

  lv_obj_t* foot = add_foot(page.screen);
  page.log_in = ui_kit::make_button(foot, {get_words(CopyId::ha_log_in), {}}, ui_kit::ButtonStyle::filled,
                                    callbacks.on_log_in);
}

void update_form(const HaPage& page, const HaView& view) {
  const bool is_note = view.error_place == HaView::ErrorPlace::top;
  ui_kit::set_text(page.note, is_note ? view.error : std::string());
  set_shown(page.note, is_note && !view.error.empty());
  set_field_text(page.url, view.url);
  set_field_text(page.username, view.username);
  set_field_text(page.password, view.has_password ? kPasswordDots : std::string_view());
  for (lv_obj_t* field : {page.url, page.username, page.password}) set_field_enabled(field, !view.is_busy);
  ui_kit::set_button_enabled(page.find, view.can_find);

  const bool is_url_error = view.error_place == HaView::ErrorPlace::url;
  const std::string& url_line = is_url_error ? view.error : view.url_hint;
  ui_kit::set_text(page.url_line, url_line);
  ui_kit::set_tone(page.url_line, is_url_error ? Tone::warn : Tone::quiet);
  set_shown(page.url_line, !url_line.empty());
  ui_kit::set_field_error(page.url, is_url_error);

  const bool is_credentials = view.error_place == HaView::ErrorPlace::credentials;
  const bool is_under_password = is_credentials || view.error_place == HaView::ErrorPlace::form;
  ui_kit::set_text(page.error, is_under_password ? view.error : std::string());
  ui_kit::set_tone(page.error, Tone::warn);
  set_shown(page.error, is_under_password && !view.error.empty());
  ui_kit::set_field_error(page.username, is_credentials);
  ui_kit::set_field_error(page.password, is_credentials);

  ui_kit::set_button_text(page.log_in, view.log_in_text);  // LOG IN, or Logging in… (off) while busy
  ui_kit::set_button_enabled(page.log_in, view.can_log_in);
}

void build_two_factor(HaPage& page, const ui_kit::Page& made, const HaPageCallbacks& callbacks) {
  lv_obj_t* column = made.column;
  lv_obj_set_scroll_dir(column, LV_DIR_NONE);  // the pad stays where it is; nothing to scroll
  add_label(column, CopyId::ha_two_factor_code);
  page.code = ui_kit::make_code_field(column);
  ui_kit::set_gap_before(page.code, Gap::in_group);
  page.code_line = ui_kit::text(column, Role::body, {}, Tone::quiet);
  ui_kit::set_gap_before(page.code_line, Gap::in_group);

  lv_obj_t* foot = add_foot(page.screen);
  page.pad = ui_kit::make_number_pad(foot, callbacks.on_digit, callbacks.on_delete);
  page.verify = ui_kit::add_number_pad_action(page.pad, get_words(CopyId::ha_verify), callbacks.on_verify);
}

void update_two_factor(const HaPage& page, const HaView& view) {
  const bool is_wrong = view.error_place == HaView::ErrorPlace::code;
  ui_kit::update_code_field(page.code, view.code, is_wrong);
  ui_kit::set_text(page.code_line, view.code_line);
  ui_kit::set_tone(page.code_line, is_wrong ? Tone::warn : Tone::quiet);
  ui_kit::set_number_pad_enabled(page.pad, !view.is_busy);
  ui_kit::set_button_enabled(page.verify, view.can_verify);
}

// A label and its value under it; the value is the owner's own text (the URL, the user name), cut when too long.
lv_obj_t* add_pair(lv_obj_t* column, CopyId label, std::string_view value, bool is_first) {
  lv_obj_t* name = ui_kit::text(column, Role::label, get_words(label));
  if (!is_first) ui_kit::set_gap_before(name, Gap::between_cards);
  lv_obj_t* shown = ui_kit::text_cut(column, Role::item, value);
  ui_kit::set_gap_before(shown, Gap::tight);
  return shown;
}

void build_logged_in(HaPage& page, const ui_kit::Page& made, const HaView& view, const HaPageCallbacks& callbacks) {
  lv_obj_t* column = made.column;
  add_pair(column, CopyId::ha_url, view.url, true);
  add_pair(column, CopyId::ha_user_name, view.username, false);
  lv_obj_t* name = ui_kit::text(column, Role::label, get_words(CopyId::sync_status));
  ui_kit::set_gap_before(name, Gap::between_cards);
  page.status = ui_kit::text(column, Role::item, view.status_text);
  ui_kit::set_gap_before(page.status, Gap::tight);
  page.stats_note = ui_kit::text(column, Role::body, {}, Tone::warn);  // HomeAssistant.dc.html `notadmin`
  ui_kit::set_gap_before(page.stats_note, Gap::between_cards);

  lv_obj_t* foot = add_foot(page.screen);
  ui_kit::make_button(foot, {get_words(CopyId::ha_log_out), {}}, ui_kit::ButtonStyle::plain, callbacks.on_log_out);
}

void update_logged_in(const HaPage& page, const HaView& view) {
  ui_kit::set_text(page.status, view.status_text);
  ui_kit::set_tone(page.status, view.is_status_warn ? Tone::warn : Tone::normal);
  ui_kit::set_text(page.stats_note, view.stats_note);
  set_shown(page.stats_note, !view.stats_note.empty());
}

}  // namespace

HaPage open_ha_page(const HaView& view, const HaPageCallbacks& callbacks) {
  const ui_kit::Page made = ui_kit::make_page({get_words(CopyId::home_assistant), {}}, callbacks.on_back,
                                              {get_words(CopyId::back), {}});
  HaPage page{.screen = made.screen, .mode = view.mode};
  switch (view.mode) {
    case HaView::Mode::form: build_form(page, made, callbacks); break;
    case HaView::Mode::two_factor: build_two_factor(page, made, callbacks); break;
    case HaView::Mode::logged_in: build_logged_in(page, made, view, callbacks); break;
  }
  update_ha_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_ha_page(const HaPage& page, const HaView& view) {
  if (view.mode != page.mode) return;  // another mode is another page
  switch (view.mode) {
    case HaView::Mode::form: return update_form(page, view);
    case HaView::Mode::two_factor: return update_two_factor(page, view);
    case HaView::Mode::logged_in: return update_logged_in(page, view);
  }
}

void open_log_out_confirm(const HaPage& page, std::function<void()> on_log_out) {
  ui_kit::open_confirm(page.screen, get_words(CopyId::ha_log_out_confirm), get_words(CopyId::ha_log_out),
                       ui_kit::ButtonStyle::filled, std::move(on_log_out), {}, get_words(CopyId::ha_log_out_detail));
}

}  // namespace home_assistant
