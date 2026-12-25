#pragma once
// Which look a code box has (GLOSSARY "Code boxes"). Pure: ui/code_entry.cpp draws it.
#include <cstddef>
#include <cstdint>

namespace ui_kit {

// filled: it holds a typed digit; caret: the next digit goes here; wrong: the code was refused.
enum class CodeBoxState { empty, filled, caret, wrong };

// The look of box index (from 0) with digit_count digits typed. A wrong code marks every box; the caret box is the
// one after the digits, and only with has_caret.
CodeBoxState get_code_box_state(size_t digit_count, int32_t index, bool is_wrong, bool has_caret);

}  // namespace ui_kit
