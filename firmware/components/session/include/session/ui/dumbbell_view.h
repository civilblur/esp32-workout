#pragma once
// What the dumbbell layer (GLOSSARY "Dumbbell view") shows. No LVGL.
#include <cstdint>
#include <optional>
#include <string>

#include "session/model/dumbbell_load.h"
#include "ui_kit/widget_specs.h"

namespace session::ui {

struct DumbbellView {
  std::string entered_label, loaded_label, unit;
  std::string entered;
  std::string loaded;
  bool is_exact = false;
  std::string each_side;
  ui_kit::DumbbellSpec drawing;
  std::string handle_label, handle;
  std::string dumbbells_label, dumbbells;
  std::optional<std::string> shortage;
  std::string other_label;
  std::string other_detail;
  std::string use_label;  // empty: there is no other load to take
  int32_t use_g = 0;      // what USE sets
  bool is_use_primary = false;
  std::string no_handle;  // not empty: there is nothing to draw, and only this shows
  // ENTERED's - and + (the caller's: find_next_load has a lighter, a heavier load).
  bool can_less = false;
  bool can_more = false;
};

DumbbellView make_dumbbell_view(const DumbbellPlan& plan, const Handle& handle, int32_t dumbbells);
// No handle at all, or not enough of them.
DumbbellView make_no_handle_view();

}  // namespace session::ui
