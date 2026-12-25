// open_pairing_page: Pairing.dc.html. The label, the code boxes, one message line, and the number pad at the bottom.
// Nothing here logs: the digits are a secret.
#include <utility>

#include "copy/copy.h"
#include "sync/ui/server_page.h"
#include "ui_kit/widgets.h"

namespace server_sync {
namespace {

using copy::CopyId;
using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

PairingPage open_pairing_page(const PairingView& view, const PairingPageCallbacks& callbacks) {
  const ui_kit::Page made = ui_kit::make_page({get_words(CopyId::pair_title), {}}, callbacks.on_back,
                                              {get_words(CopyId::back), {}});
  PairingPage page{.screen = made.screen};
  page.set_address =
      ui_kit::make_compact_button(made.header, get_words(CopyId::set_address), callbacks.on_set_address);
  lv_obj_set_scroll_dir(made.column, LV_DIR_NONE);  // the pad stays where it is; nothing to scroll
  ui_kit::text(made.column, Role::label, get_words(CopyId::pairing_code));
  page.boxes = ui_kit::make_code_boxes(made.column, view.boxes);
  ui_kit::set_gap_before(page.boxes, Gap::in_group);
  page.message = ui_kit::text(made.column, Role::body, view.message, Tone::quiet);
  ui_kit::set_gap_before(page.message, Gap::in_group);

  lv_obj_t* foot = ui_kit::stack(page.screen, Gap::paragraph);
  ui_kit::set_inset_sides(foot, ui_kit::Inset::screen);
  ui_kit::set_edges(foot, Gap::paragraph, Gap::between_cards);
  page.pad = ui_kit::make_number_pad(foot, callbacks.on_digit, callbacks.on_delete);

  update_pairing_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_pairing_page(const PairingPage& page, const PairingView& view) {
  ui_kit::update_code_boxes(page.boxes, view.boxes);
  ui_kit::set_text(page.message, view.message);
  ui_kit::set_tone(page.message, view.is_message_warn ? Tone::warn : Tone::quiet);
  if (view.shows_set_address) {
    lv_obj_remove_flag(page.set_address, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(page.set_address, LV_OBJ_FLAG_HIDDEN);
  }
  ui_kit::set_number_pad_enabled(page.pad, view.is_pad_enabled);
}

}  // namespace server_sync
