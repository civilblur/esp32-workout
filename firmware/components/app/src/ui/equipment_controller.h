#pragma once
// SETTINGS' equipment pages (internal to the app slice): Weight plates, Handles, one handle and its name page. It holds
// the draft being edited and writes it on SAVE. It lives from the row's tap until back leaves its first page. Runs on
// the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "app/app.h"
#include "journal/model/record.h"
#include "lvgl.h"
#include "settings/model/equipment_draft.h"
#include "settings/ui/equipment_pages.h"

namespace app::ui {

class EquipmentController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a page of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
  };

  EquipmentController(const AppPorts& ports, Hooks hooks);
  ~EquipmentController();
  EquipmentController(const EquipmentController&) = delete;
  EquipmentController& operator=(const EquipmentController&) = delete;

  void open_plates();
  void open_handles();

 private:
  // A callback for a widget of the page on show: nothing once the controller is gone, the page is left or a save is on
  // its way.
  std::function<void()> guard(std::function<void()> then);
  // `then` from the main loop, if the page asking is still on show: for whatever rebuilds or leaves the page.
  void post(std::function<void()> then);
  void adopt(lv_obj_t* screen);

  settings::ui::EquipmentView make_plates();
  void show_plates();
  void step_plate(size_t index, int32_t delta);
  void open_add_plate();
  settings::ui::AddPlateView make_add_plate();
  void step_new_plate(int32_t delta);
  void add_new_plate();
  void save_plates();

  settings::ui::EquipmentView make_handle();
  void show_handles();
  void open_handle(const journal::RecordId& id);
  void add_handle();
  void show_handle();
  void open_name();
  void refresh_handle();
  void save_handle();
  void delete_handle();

  // Writes the records; `done` when they are on flash, else the page shows that they are not (`failed`).
  void save(std::vector<journal::Record> records, std::function<void()> done, std::function<void()> failed);
  // Back from an editor: at once when clean, else after the discard question.
  void leave(const settings::ui::EquipmentView& view, bool is_dirty, std::function<void()> then);

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  uint32_t page_number_ = 0;  // bumped with every page loaded
  settings::ui::EquipmentPage page_;
  settings::ui::AddPlateLayer layer_;
  settings::PlatesDraft plates_;
  settings::HandleDraft handle_;
  int32_t new_plate_g_ = 0;
  bool is_saving_ = false;
  bool has_failed_ = false;
};

}  // namespace app::ui
