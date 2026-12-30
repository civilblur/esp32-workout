#pragma once
// The entity picker (GLOSSARY "Entity picker", EntityPicker.dc.html): a quick choice layer over the screen that opened
// it (ruling R26: a layer with ×, not a page), built from its view (home_assistant/ui/entity_picker_view.h). It
// fetches its options once as it opens (EntityPickerSource) and again only on TRY AGAIN; search and segments filter
// what it holds. The search keyboard docks across the screen's bottom. Every change to the layer runs from a posted
// job, never inside a tap's own event; an answer that comes after the layer closed, or for an older fetch, is
// dropped. Runs on the main loop; nothing here logs.

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/entity_picker_source.h"
#include "lvgl.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

struct EntityPickerPorts {
  EntityPickerSource& source;
  shared::Scheduler& scheduler;
  // LOG IN on the logged-out picker: the layer closes (nothing picked), then this opens the Home Assistant page.
  std::function<void()> open_ha_page;
};

// Opens the picker over screen. selected_id: the entity chosen now (marked; none: the pinned row, if the spec has
// one). A row's tap closes the layer, then on_pick gets its entity; the pinned row's gets nullopt. × closes it and
// calls nothing.
void open_entity_picker(lv_obj_t* screen, const EntityPickerPorts& ports, const PickerSpec& spec,
                        std::optional<std::string> selected_id,
                        std::function<void(std::optional<EntityOption>)> on_pick);

// The picker of several (spec.is_multi): ticked, the entities ticked now, in their order. A row's tap ticks it (at the
// end of the list; not past spec.max_ticked) or unticks it, the pinned row's unticks all, and the layer stays open.
// × closes it; on_change then gets the whole list once, if it differs from `ticked` (also when the layer goes with
// its screen; from the main loop). One saved record for one choice (code review 2026-12-29).
void open_entity_multi_picker(lv_obj_t* screen, const EntityPickerPorts& ports, const PickerSpec& spec,
                              std::vector<EntityOption> ticked,
                              std::function<void(std::vector<EntityOption>)> on_change);

}  // namespace home_assistant
