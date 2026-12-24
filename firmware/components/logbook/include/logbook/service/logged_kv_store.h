#pragma once
// A KvStore that tells the event log which key changed (GLOSSARY "Event log"): every write and erase that worked notes
// "set <namespace>/<key>" or "erase …". The value never reaches the log, so neither does a Wi-Fi password
// (`network/wifi` holds the saved networks with their passwords). The app wraps each of its stores in one when the
// device gives it an event log (app::start_app). Pure.
#include <string>
#include <string_view>

#include "logbook/port/event_log.h"
#include "shared/port/kv_store.h"

namespace logbook {

class LoggedKvStore final : public shared::KvStore {
 public:
  LoggedKvStore(shared::KvStore& store, EventLog& log, std::string_view name_space);

  shared::Result<std::string> read_string(std::string_view key) const override;
  shared::Result<void> write_string(std::string_view key, std::string_view value) override;
  shared::Result<void> erase_key(std::string_view key) override;
  shared::Result<void> erase_all_keys() override;
  bool is_empty() const override;

 private:
  shared::KvStore& store_;
  EventLog& log_;
  std::string name_space_;
};

}  // namespace logbook
