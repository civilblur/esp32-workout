#pragma once
// What the entity picker layer (GLOSSARY "Entity picker", EntityPicker.dc.html) shows, as plain data: no LVGL. Every
// word comes from the copy table but the entities' own names and ids (Home Assistant's, cut where too long). Rules
// (NERV OS "The entity picker", UX review of 6a-6):
// - search finds the text anywhere in the name or the entity id, ASCII case ignored; while the keyboard is open every
//   kind is searched and no segments show; when it closes the segments come back on ALL (finding 8);
// - segments only when more than one kind has entities: ALL, then SCRIPT, SCENE, AUTOMATION, BUTTON (button and
//   input_button together, finding 9) in the spec's order; a media player picker has ALL / ACTIVE / AVAILABLE;
// - the pinned row (None) shows above the rows whatever the search, the segment or the load (finding 15);
// - a row's state only where the spec shows states (finding 6), as a copy word (On, Off, …).
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/entity_picker_source.h"

namespace home_assistant {

enum class PickerLoad { loading, loaded, failed, too_large, logged_out };

// The most rows the layer builds for the filter (ruling R33; the pinned row not counted): past it, a line asks to
// search. Search and segments still cover every option held.
inline constexpr size_t kPickerRowsMax = 60;

// What the layer holds: the options as fetched (once, until TRY AGAIN), the search and the segment.
struct PickerEntry {
  PickerLoad load = PickerLoad::loading;
  std::vector<EntityOption> options;  // loaded: what the source gave
  std::string search_text;
  bool is_typing = false;  // the keyboard shows
  size_t segment = 0;      // the chosen one, 0 = ALL; the layer sets it back to 0 when the keyboard closes
  std::optional<std::string> selected_id;  // the entity chosen now; none: the pinned row, if the spec has one
  std::vector<std::string> ticked_ids;     // spec.is_multi: the entities ticked now; none: the pinned row
};

struct PickerRow {
  std::string name;        // Home Assistant's friendly name
  std::string entity_id;   // the line under it
  std::string state_text;  // a copy word; empty: none shown
  bool is_selected = false;  // spec.is_multi: ticked
  bool is_dim = false;       // spec.is_multi at max_ticked, not ticked: it takes no tick
  size_t option_index = 0;  // into PickerEntry::options
};

struct EntityPickerView {
  enum class Action { none, try_again, log_in };

  std::string title;
  std::string intro;  // the spec's line under the header; empty: none
  bool has_search = true;  // not when logged out, nor when Home Assistant lists none or too many
  std::string search_placeholder;
  std::string search_text;
  std::string clear_text;              // the field's CLEAR, shown while it holds text
  std::vector<std::string> segments;   // empty: none shown
  size_t selected_segment = 0;
  std::string pinned_label;            // empty: no pinned row
  std::string pinned_detail;           // its second line; empty: one line
  bool is_pinned_selected = false;
  bool is_multi = false;               // checkboxes; a tap ticks or unticks and the layer stays
  std::string full_line;               // spec.is_multi at max_ticked: under the pinned row; empty: none
  std::vector<PickerRow> rows;          // at most kPickerRowsMax
  std::string more_text;                // under the rows when the filter left more than them: Search to see more
  std::string notice;  // in place of the rows (under the pinned row): Loading…, Nothing matches, …; empty: none
  bool is_notice_warn = false;
  Action action = Action::none;  // a button under the notice
  std::string action_text;
};

EntityPickerView make_entity_picker_view(const PickerSpec& spec, const PickerEntry& entry);

// The copy word for an entity's state (On, Off, Playing, Unavailable, …); empty for one without a word.
std::string_view to_entity_state_text(std::string_view state);

// The load a failed fetch leaves: logged_out for auth_rejected (no session), too_large for a list past the caps
// (TRY AGAIN, its own words), else failed (TRY AGAIN).
PickerLoad to_failed_load(shared::Error error);

}  // namespace home_assistant
