#include "ui_kit/model/code_box.h"

namespace ui_kit {

CodeBoxState get_code_box_state(size_t digit_count, int32_t index, bool is_wrong, bool has_caret) {
  if (is_wrong) return CodeBoxState::wrong;
  const auto position = static_cast<size_t>(index);
  if (position < digit_count) return CodeBoxState::filled;
  if (position == digit_count && has_caret) return CodeBoxState::caret;
  return CodeBoxState::empty;
}

}  // namespace ui_kit
