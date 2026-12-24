#pragma once
// What ui_kit records about the objects it makes, for the simulator's layout checks (sim/sim_layout_check.cpp):
// a text's role, a container's spacing role, a card's kind and layout key. Screens never read these.
#include <optional>
#include <string>

#include "lvgl.h"
#include "ui_kit/roles.h"

namespace ui_kit::tags {

enum class Kind {
  text,       // a label or a line of parts in a type role
  icon,       // an icon glyph: its box is its drawn box
  container,  // a stack, line or wrap: items gap apart
  card,       // a card: Inset::card on all sides
  widget,     // a ui_kit widget's own inside (a switch, a field, a key row): fixed geometry, not a spacing role
  value_box,  // a value block's value box (the layout check records its top)
};

struct Tag {
  Kind kind = Kind::widget;
  Role role = Role::body;                // text: its role
  int32_t icon_px = 0;                   // icon: its box
  std::optional<Gap> gap;                // container, card: the gap between its items
  std::optional<Gap> gap_before;         // any: the gap before it in its container, when not the container's
  bool is_column = true;                 // container: column (stack) or row (line, wrap)
  std::optional<CardKind> card_kind;     // card
  std::string layout_key;                // card, ring: what the layout check compares it with
  bool is_lines = false;                 // the left column of a value card: its items' tops are the line tops
  bool is_whole = false;                 // the gap check measures this box's edges, not its contents' (a centred body)
  bool is_centred = false;               // its texts and icons are centred in it across (a tab, a segment, a button):
                                         // the layout check measures each line's ink (owner 2026-12-09)
  bool is_section = false;               // a page's section (a grouped list, a box starting with a section header) or
                                         // its footer: the next section stands Gap::between_sections after it
};

// The tag of obj, or nullptr when ui_kit did not make it.
const Tag* get_tag(const lv_obj_t* obj);

// For ui_kit's own widgets: marks obj as made by ui_kit with a fixed inside (Kind::widget), or with a spacing role.
Tag& tag(lv_obj_t* obj, Kind kind);

}  // namespace ui_kit::tags
