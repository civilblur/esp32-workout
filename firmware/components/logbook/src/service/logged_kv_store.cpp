#include "logbook/service/logged_kv_store.h"

namespace logbook {

LoggedKvStore::LoggedKvStore(shared::KvStore& store, EventLog& log, std::string_view name_space)
    : store_(store), log_(log), name_space_(name_space) {}

shared::Result<std::string> LoggedKvStore::read_string(std::string_view key) const { return store_.read_string(key); }

bool LoggedKvStore::is_empty() const { return store_.is_empty(); }

shared::Result<void> LoggedKvStore::write_string(std::string_view key, std::string_view value) {
  shared::Result<void> written = store_.write_string(key, value);
  if (written) log_.note_setting(name_space_, key, SettingChange::written);  // the key only
  return written;
}

shared::Result<void> LoggedKvStore::erase_key(std::string_view key) {
  shared::Result<void> erased = store_.erase_key(key);
  if (erased) log_.note_setting(name_space_, key, SettingChange::erased);
  return erased;
}

shared::Result<void> LoggedKvStore::erase_all_keys() {
  const bool was_empty = store_.is_empty();  // setup's erase at each first-run start finds nothing: no record
  shared::Result<void> erased = store_.erase_all_keys();
  if (erased && !was_empty) log_.note_setting(name_space_, "", SettingChange::erased_all);
  return erased;
}

}  // namespace logbook
