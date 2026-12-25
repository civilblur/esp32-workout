// make_status_word, make_server_value: see sync/ui/sync_status_text.h.
#include <initializer_list>
#include <span>

#include "copy/copy.h"
#include "sync/ui/sync_status_text.h"

namespace server_sync {
namespace {

using copy::CopyId;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string_view> values) {
  return copy::format_copy(id, copy::Language::en, std::span(values.begin(), values.size()));
}

std::string format_count(CopyId id, uint64_t count) { return format_word(id, {std::to_string(count)}); }

}  // namespace

std::string make_status_word(const SyncStatus& status) {
  if (status.state == SyncState::not_paired) return get_word(CopyId::status_not_paired);
  // A stopped sync can't drain its waiting records: the owner must act, so the stop wins over the count.
  if (status.state == SyncState::refused || status.state == SyncState::journal_full) {
    return get_word(CopyId::status_sync_stopped);
  }
  if (status.waiting_count > 0) return format_count(CopyId::status_waiting, status.waiting_count);
  if (status.state == SyncState::offline) return get_word(CopyId::status_offline);
  if (status.state == SyncState::synced) return get_word(CopyId::status_synced);
  return {};  // paired, no cycle ended yet
}

std::string make_server_value(const SyncStatus& status, std::string_view synced_clock_text) {
  switch (status.state) {
    case SyncState::not_paired:
      return get_word(CopyId::sync_not_paired);
    case SyncState::offline:
      return get_word(CopyId::sync_unreachable);
    case SyncState::refused:
      return get_word(CopyId::sync_refused);
    case SyncState::journal_full:
      return get_word(CopyId::sync_journal_full);
    case SyncState::paired:
    case SyncState::synced:
      break;
  }
  if (status.waiting_count > 0) return format_count(CopyId::sync_waiting, status.waiting_count);
  if (status.state == SyncState::synced) {
    if (synced_clock_text.empty()) return get_word(CopyId::sync_synced);
    return format_word(CopyId::sync_synced_at, {synced_clock_text});
  }
  return get_word(CopyId::sync_paired);
}

}  // namespace server_sync
