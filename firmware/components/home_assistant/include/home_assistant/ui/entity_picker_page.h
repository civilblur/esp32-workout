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

}  // namespace home_assistant
