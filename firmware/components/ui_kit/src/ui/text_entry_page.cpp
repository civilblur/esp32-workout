// open_text_entry_page: DESIGN-LANGUAGE's "Edit" page for typing a text. The header is ‹ BACK with no title, then the
// label, the field and the keyboard pinned to the bottom, whose return key is the only way to finish.
#include <algorithm>
#include <utility>

#include "copy/copy.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kNoteLines = 3;

// Runs `job` on the main loop's next pass: never inside the event that asked for it.
void run_later(std::function<void()> job) {
  lv_async_call(
      [](void* data) {
        const std::unique_ptr<std::function<void()>> held(static_cast<std::function<void()>*>(data));
        (*held)();
      },
      new std::function<void()>(std::move(job)));
}

// The field grown to kNoteLines lines of the text, which then wraps.
void make_multi_line(lv_obj_t* field, lv_obj_t* textarea) {
  const int32_t height = size(Size::note_field);
  const int32_t text_height = kNoteLines * line_box(Role::item);
  lv_textarea_set_one_line(textarea, false);
  lv_obj_set_height(textarea, text_height);
  lv_obj_set_height(field, height);
  lv_obj_set_style_pad_ver(field, (height - text_height) / 2 - kSeparatorPx, 0);
}

}  // namespace

lv_obj_t* open_text_entry_page(const TextEntrySpec& spec) {
  const Page page = make_page({}, spec.on_back, {std::string(copy::get_copy(copy::CopyId::back, copy::Language::en)), {}});
  lv_obj_set_scroll_dir(page.column, LV_DIR_NONE);  // the keyboard stays pinned; the page does not move

  text(page.column, Role::label, spec.label);
  lv_obj_t* field = nullptr;
  lv_obj_t* textarea = nullptr;
  if (spec.is_password) {
    const auto words = [](copy::CopyId id) {
      return BilingualText{std::string(copy::get_copy(id, copy::Language::en)), {}};
    };
    field = make_password_field(page.column, spec.text, words(copy::CopyId::show_password),
                                words(copy::CopyId::hide_password), false);
    textarea = get_password_field_textarea(field);
  } else {
    field = make_text_field(page.column, spec.text, {});
    textarea = get_text_field_textarea(field);
    if (spec.is_multi_line) make_multi_line(field, textarea);
  }
  set_gap_before(field, Gap::tight);
  if (spec.stops_at_max) lv_textarea_set_max_length(textarea, static_cast<uint32_t>(spec.max_bytes));

  const size_t max_bytes = spec.max_bytes;
  const bool allows_empty = spec.allows_empty;
  ReturnKey done{spec.return_word,
                 [textarea, on_done = spec.on_done] {
                   if (!on_done) return;
                   // on_done gets its own copy, then this closure's is overwritten: a password typed here leaves no
                   // bytes behind (a move would, for a short one, in the string's own small buffer).
                   run_later([on_done, typed = std::string(lv_textarea_get_text(textarea))]() mutable {
                     on_done(typed);
                     std::fill(typed.begin(), typed.end(), '\0');
                   });
                 },
                 [max_bytes, allows_empty](std::string_view typed) {
                   return typed.size() <= max_bytes && (allows_empty || !typed.empty());
                 }};
  lv_obj_t* keyboard = make_keyboard(page.screen, KeyboardMode::full, std::move(done));
  pin_keyboard(keyboard, textarea);
  lv_screen_load(page.screen);
  return page.screen;
}

}  // namespace ui_kit
