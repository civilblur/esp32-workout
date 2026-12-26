#pragma once
// What the Presence sensor page and SCREEN's Presence sensor row show (WakeOnPresence.dc.html, Settings.dc.html;
// GLOSSARY "Presence sensor", "Presence"), as plain data with every word from the copy table: no LVGL. Built from the
// ScreenService and the Home Assistant choices (the sensor's name: the service keeps only its id); the app's controller
// adds the callbacks.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "display/model/ha_choices.h"
#include "display/service/screen_service.h"
#include "display/ui/screen_views.h"
#include "home_assistant/service/entity_picker_source.h"

namespace display::ui {

// SCREEN's row: the sensor's name, or Off with none (ruling R12; the choice is kept while logged out).
std::string make_presence_sensor_row_text(const HaChoices& choices);

// The picker PRESENCE SENSOR opens: binary sensors (kPresenceDomains) whose device class is occupancy, presence or
// motion (is_presence_sensor), with their states (make_presence_state_text), None pinned first (no sensor).
home_assistant::PickerSpec make_presence_sensor_picker_spec();
// A presence sensor's state in the picker, as the page says it: on Someone there, off No one there, else the picker's
// own word (Unavailable, Unknown).
std::string make_presence_state_text(std::string_view state);

struct PresenceSensorView {
  std::string title;  // the header's
  std::string back;
  std::string sensor_label;  // PRESENCE SENSOR
  std::string sensor_name;   // the sensor's name, or None
  // At the row's right: Someone there, No one there, Unknown (dim: presence unknown, the sensor unavailable, Home
  // Assistant away or connecting, no state yet), or empty (no sensor, logged out).
  std::string state_text;
  bool is_state_dim = false;
  std::vector<ScreenNote> notes;  // the lines under the row
  std::function<void()> on_sensor = {};  // the PRESENCE SENSOR row: the picker
  std::function<void()> on_back = {};
};

PresenceSensorView make_presence_sensor_view(const ScreenService& screen, const HaChoices& choices);

}  // namespace display::ui
