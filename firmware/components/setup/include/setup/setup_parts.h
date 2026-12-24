#pragma once
// Parts the setup screens share, so they look and word things the same way.
#include <functional>
#include <string>
#include <vector>

#include "copy/copy.h"
#include "copy/language.h"
#include "lvgl.h"
#include "setup/setup_views.h"
#include "ui_kit/bilingual_text.h"
#include "ui_kit/widgets.h"

namespace setup::parts {

// An object with no theme style: transparent, not clickable, not scrollable, sized to its content.
lv_obj_t* make_box(lv_obj_t* parent);

// The languages shown, primary first.
std::vector<copy::Language> get_languages(const copy::LanguageMode& mode);

// Text that is the same in every language (a network's name): one line.
inline ui_kit::BilingualText as_is(std::string text) { return {std::move(text), {}}; }

// The copy row with one value filled in, in each shown language.
ui_kit::BilingualText to_bilingual(copy::CopyId id, const copy::LanguageMode& mode, const std::string& value);

// The words of a copy row in the primary language only (a row's value at the right is one language).
std::string get_primary(copy::CopyId id, const copy::LanguageMode& mode);
std::string get_primary(copy::CopyId id, const copy::LanguageMode& mode, const std::string& value);

// ui_kit::set_row_description with a copy row, in the primary language.
void add_description(lv_obj_t* row, copy::CopyId id, const copy::LanguageMode& mode);

// make_page with "‹ Back" (or no back button when on_back is empty).
ui_kit::Page make_setup_page(const ui_kit::BilingualText& title, const copy::LanguageMode& mode,
                             std::function<void()> on_back);

}  // namespace setup::parts
