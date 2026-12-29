#pragma once
// Settings → HOME ASSISTANT → Rest alarm on Home Assistant (internal to the app slice; RestAlarm.dc.html, GLOSSARY
// "Rest alarm on Home Assistant"): the page, PICK NOTIFY ACTION / PICK MEDIA PLAYER (the Settings rows' own pickers),
// PAIR WITH SERVER (the Server page) and SEND TEST. Reads and writes the `ha_settings` record through
// HaSettingsController: a choice applies at once. The Speaker's sound and its length come from the `settings` record
// (the web's REST ALARM, Alarm stops after). It lives from the row's tap until back leaves for SETTINGS (or LOG IN
// opens the Home Assistant page, PAIR WITH SERVER the Server page). Runs on the main loop.
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/entity_picker_source.h"
#include "home_assistant/ui/rest_alarm_page.h"
#include "home_assistant/ui/rest_alarm_views.h"
#include "lvgl.h"

namespace app::ui {

class RestAlarmController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
    std::function<void()> open_home_assistant;          // LOG IN; may free the controller
    std::function<void()> open_server;                  // PAIR WITH SERVER; may free the controller
  };

  // ha_settings: AppController's, which outlives this.
  RestAlarmController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks);
  ~RestAlarmController();
  RestAlarmController(const RestAlarmController&) = delete;
  RestAlarmController& operator=(const RestAlarmController&) = delete;

  void open();
  void refresh();  // the store or Home Assistant's status changed: the page, if it shows

 private:
  home_assistant::RestAlarmView make_view();
  void fill();
  void choose(int32_t choice);
  void open_pick();  // the Server page (PAIR WITH SERVER)
  void open_notify_pick();  // the Notify action row's picker
  void open_speaker_pick();  // the Alarm speaker row's picker
  void send_test();
  void change(const std::function<void(home_assistant::HaSettings&)>& change, std::string_view line);
  std::string make_message() const;
  std::function<void()> post(std::function<void()> then);  // from the main loop, never inside a tap's own event
  void open_picker(const home_assistant::PickerSpec& spec, std::optional<std::string> selected_id,
                   std::function<void(std::optional<home_assistant::EntityOption>)> on_pick);
  void log(std::string_view line) const;

  AppPorts ports_;
  HaSettingsController& ha_settings_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  home_assistant::EntityPickerSource picker_source_;
  home_assistant::RestAlarmPage page_;  // while it shows
  home_assistant::RestAlarmTest test_ = home_assistant::RestAlarmTest::idle;
  shared::Error test_error_ = shared::Error::remote_rejected;
  uint32_t test_count_ = 0;  // an answer for an older test, or after a change, says nothing
  std::string test_names_;   // the speakers the last test plays on (its line, STOP TEST's), and how many
  size_t test_speakers_ = 0;
  bool has_failed_ = false;  // the last change was refused: its line shows
};

}  // namespace app::ui
