#pragma once
// What the app tells the event log (GLOSSARY "Event log"). The device's is logbook::Logbook behind a lock
// (logbook/adapter/device_logbook.h); the simulator has none. Calls never block on flash: records wait in RAM.
#include <string_view>

#include "shared/model/error.h"
#include "shared/model/link_state.h"

namespace logbook {

enum class SettingChange { written, erased, erased_all };

class EventLog {
 public:
  virtual ~EventLog() = default;
  // The link as the services take it: "wifi up" and "wifi lost" once per change; joining changes nothing.
  virtual void note_link(shared::LinkState link) = 0;
  // One failed fetch (a request to a server): counted, and one record an hour says how many.
  virtual void note_fetch_failure(shared::Error error) = 0;
  // The clock was set: "sntp", "date header" (SL's reply) or "system" (already set at the start).
  virtual void note_clock_set(std::string_view source) = 0;
  // A stored setting changed: which namespace and key, never the value (so never a Wi-Fi password).
  virtual void note_setting(std::string_view name_space, std::string_view key, SettingChange change) = 0;
};

}  // namespace logbook
