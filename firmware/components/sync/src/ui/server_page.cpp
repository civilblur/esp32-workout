// open_server_page: see sync/ui/server_page.h. The Server page is a list and one button (DESIGN-LANGUAGE "rare
// actions").
#include <algorithm>
#include <utility>

#include "copy/copy.h"
#include "sync/ui/server_page.h"
#include "ui_kit/widgets.h"

namespace server_sync {
namespace {

using copy::CopyId;
using ui_kit::Role;
using ui_kit::Tone;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// The address is the owner's own text, never upper-cased: as wide as its words, at most half the row, then cut.
void set_address_text(lv_obj_t* label, const std::string& text) {
  lv_obj_t* row = lv_obj_get_parent(lv_obj_get_parent(label));
  lv_obj_update_layout(row);
  const int32_t fitted = ui_kit::text_width(Role::body, text) + 1;  // a pixel to spare: cut only when too long
  const int32_t width = std::min(fitted, lv_obj_get_width(row) / 2);
  lv_obj_set_width(label, width);
  ui_kit::set_text(label, text);
}

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace

ServerPage open_server_page(const ServerView& view, const ServerPageCallbacks& callbacks) {
  const ui_kit::Page made = ui_kit::make_page({get_words(CopyId::server), {}}, callbacks.on_back,
                                              {get_words(CopyId::back), {}});
  ServerPage page{.screen = made.screen};
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  lv_obj_t* address_row =
      ui_kit::add_list_row(list, {get_words(CopyId::server_address), {}}, {}, true, callbacks.on_address);
  page.address = ui_kit::text_cut(ui_kit::add_row_value(address_row), Role::body, {}, Tone::quiet);
  lv_obj_t* status_row = ui_kit::add_list_row(list, {get_words(CopyId::sync_status), {}}, {}, false, {});
  page.status = ui_kit::text(ui_kit::add_row_value(status_row), Role::body, view.status_text, Tone::quiet);
  page.notice = ui_kit::paragraph(made.column, Role::body, {}, Tone::warn);
  page.pair = ui_kit::make_button(made.column, {get_words(CopyId::pair), {}}, ui_kit::ButtonStyle::filled,
                                  callbacks.on_pair);
  page.unpair = ui_kit::make_button(made.column, {get_words(CopyId::unpair), {}}, ui_kit::ButtonStyle::plain,
                                    callbacks.on_unpair);
  update_server_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_server_page(const ServerPage& page, const ServerView& view) {
  set_address_text(page.address, view.address_text);
  ui_kit::set_text(page.status, view.status_text);
  ui_kit::set_text(page.notice, view.notice.value_or(std::string()));
  set_shown(page.notice, view.notice.has_value());
  set_shown(page.pair, !view.is_paired);
  set_shown(page.unpair, view.is_paired);
}

void open_unpair_confirm(const ServerPage& page, std::function<void()> on_unpair) {
  ui_kit::open_confirm(page.screen, get_words(CopyId::unpair_confirm), get_words(CopyId::unpair),
                       ui_kit::ButtonStyle::destructive, std::move(on_unpair));
}

}  // namespace server_sync
