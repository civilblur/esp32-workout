#pragma once
// Settings → HOME ASSISTANT → Trigger buttons (internal to the app slice; GLOSSARY "Trigger buttons page", "Trigger
// button page"): the list page, a button's page as a draft with SAVE, its LABEL keyboard page, RUNS' entity picker
// and the confirm boxes. Reads and writes the trigger records and the auto workout music switch through
// HaSettingsController; reads the entities' names once per list (the picker's fetch), so a row says what it runs. It
// lives from the row's tap until back leaves for SETTINGS (or LOG IN opens the Home Assistant page). Runs on the main
// loop.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/entity_picker_source.h"
#include "lvgl.h"
#include "trigger/model/trigger_record.h"
#include "trigger/ui/trigger_pages.h"
#include "trigger/ui/trigger_views.h"

namespace app::ui {

class TriggerSettingsController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
    std::function<void()> open_home_assistant;          // LOG IN; may free the controller
  };

  // ha_settings: AppController's, which outlives this.
  TriggerSettingsController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks);
  ~TriggerSettingsController();
  TriggerSettingsController(const TriggerSettingsController&) = delete;
  TriggerSettingsController& operator=(const TriggerSettingsController&) = delete;

  void open();     // the list page
  void refresh();  // the store or Home Assistant's status changed: the list page, if it shows

 private:
  trigger::ui::TriggerListView make_list_view();
  void open_list();
  void fill_list();
  void fetch_names();
  void open_edit(std::optional<trigger::TriggerButton> saved);
  trigger::ui::TriggerEditView make_edit_view();
  void show_edit();  // the button's page again (after the keyboard page)
  void fill_edit();
  void open_label();
  void open_runs();
  void leave_edit();
  void save();
  void delete_button();
  std::optional<trigger::TriggerButton> find_workout_music() const;
  std::string make_not_saved() const;
  std::function<void()> post(std::function<void()> then);  // from the main loop, never inside a tap's own event
  void log(std::string_view line) const;

  AppPorts ports_;
  HaSettingsController& ha_settings_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  home_assistant::EntityPickerSource picker_source_;
  std::vector<home_assistant::EntityOption> names_;  // the action entities as last read; empty: not read
  bool is_fetching_names_ = false;
  std::vector<trigger::TriggerButton> buttons_;  // as the list shows them
  trigger::ui::TriggerListPage list_;  // while it shows
  trigger::ui::TriggerEditPage edit_;  // while it shows
  trigger::ui::TriggerDraft draft_;
  bool is_saving_ = false;  // a save or delete is waiting for the store
  bool has_failed_ = false;  // the page's last write was refused: its line shows
};

}  // namespace app::ui
