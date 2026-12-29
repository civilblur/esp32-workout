#pragma once
// Opens Home Assistant's entity picker for one of the app's controllers (internal to the app slice): SETTINGS'
// Notify action and Media player, the Screen settings pages' sensor and light, a trigger button's RUNS. Nothing it
// was handed runs once the controller is gone (its `alive`). Runs on the main loop.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/entity_picker_source.h"
#include "home_assistant/ui/entity_picker_page.h"
#include "lvgl.h"
#include "shared/port/scheduler.h"

namespace app::ui {

struct PickerOwner {
  ::home_assistant::EntityPickerSource& source;
  shared::Scheduler& scheduler;
  std::weak_ptr<bool> alive;          // the controller's: expired, nothing below runs
  std::function<void()> open_ha_page;  // LOG IN on the logged-out picker
};

// The picker over `screen` (home_assistant::open_entity_picker), with the owner's alive guard on LOG IN and the pick.
inline void open_owned_picker(lv_obj_t* screen, const PickerOwner& owner, const ::home_assistant::PickerSpec& spec,
                              std::optional<std::string> selected_id,
                              std::function<void(std::optional<::home_assistant::EntityOption>)> on_pick) {
  ::home_assistant::open_entity_picker(
      screen,
      {.source = owner.source,
       .scheduler = owner.scheduler,
       .open_ha_page =
           [alive = owner.alive, open_ha_page = owner.open_ha_page] {
             if (!alive.expired() && open_ha_page) open_ha_page();
           }},
      spec, std::move(selected_id),
      [alive = owner.alive, on_pick = std::move(on_pick)](std::optional<::home_assistant::EntityOption> option) {
        if (!alive.expired() && on_pick) on_pick(std::move(option));
      });
}

// The picker of several (home_assistant::open_entity_multi_picker), with the owner's alive guard on LOG IN and each
// change.
inline void open_owned_multi_picker(lv_obj_t* screen, const PickerOwner& owner, const ::home_assistant::PickerSpec& spec,
                                    std::vector<::home_assistant::EntityOption> ticked,
                                    std::function<void(std::vector<::home_assistant::EntityOption>)> on_change) {
  ::home_assistant::open_entity_multi_picker(
      screen,
      {.source = owner.source,
       .scheduler = owner.scheduler,
       .open_ha_page =
           [alive = owner.alive, open_ha_page = owner.open_ha_page] {
             if (!alive.expired() && open_ha_page) open_ha_page();
           }},
      spec, std::move(ticked),
      [alive = owner.alive, on_change = std::move(on_change)](std::vector<::home_assistant::EntityOption> list) {
        if (!alive.expired() && on_change) on_change(std::move(list));
      });
}

}  // namespace app::ui
