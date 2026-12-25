#include <doctest/doctest.h>

#include "copy/copy.h"
#include "sync/ui/sync_status_text.h"

namespace {

using server_sync::SyncState;
using server_sync::SyncStatus;

SyncStatus make_status(SyncState state, uint64_t waiting_count = 0) {
  SyncStatus status;
  status.state = state;
  status.waiting_count = waiting_count;
  return status;
}

}  // namespace

TEST_CASE("sync_status_copy.status_words") {
  CHECK(server_sync::make_status_word(make_status(SyncState::not_paired)) == "NOT PAIRED");
  CHECK(server_sync::make_status_word(make_status(SyncState::not_paired, 3)) == "NOT PAIRED");
  CHECK(server_sync::make_status_word(make_status(SyncState::synced, 3)) == "3 WAITING");
  CHECK(server_sync::make_status_word(make_status(SyncState::offline, 3)) == "3 WAITING");
  CHECK(server_sync::make_status_word(make_status(SyncState::offline)) == "OFFLINE");
  CHECK(server_sync::make_status_word(make_status(SyncState::synced)) == "SYNCED");
  CHECK(server_sync::make_status_word(make_status(SyncState::refused)) == "SYNC STOPPED");
  CHECK(server_sync::make_status_word(make_status(SyncState::journal_full)) == "SYNC STOPPED");
  // A stopped sync can't drain its waiting records: the owner must act, so the stop wins (controller, fix round 1).
  CHECK(server_sync::make_status_word(make_status(SyncState::refused, 3)) == "SYNC STOPPED");
  CHECK(server_sync::make_status_word(make_status(SyncState::journal_full, 3)) == "SYNC STOPPED");
  CHECK(server_sync::make_status_word(make_status(SyncState::paired)).empty());
}

TEST_CASE("sync_status_copy.server_values") {
  CHECK(server_sync::make_server_value(make_status(SyncState::not_paired, 3), "07:30") == "Not paired");
  CHECK(server_sync::make_server_value(make_status(SyncState::offline, 3), "07:30") == "Server unreachable");
  CHECK(server_sync::make_server_value(make_status(SyncState::refused, 3), "07:30") == "Refused by the server");
  CHECK(server_sync::make_server_value(make_status(SyncState::journal_full, 3), "07:30") == "Journal full");
  CHECK(server_sync::make_server_value(make_status(SyncState::synced, 3), "07:30") == "3 waiting");
  CHECK(server_sync::make_server_value(make_status(SyncState::paired, 3), "") == "3 waiting");
  CHECK(server_sync::make_server_value(make_status(SyncState::synced), "07:30") == "Synced 07:30");
  CHECK(server_sync::make_server_value(make_status(SyncState::synced), "") == "Synced");
  CHECK(server_sync::make_server_value(make_status(SyncState::paired), "07:30") == "Paired");
}

TEST_CASE("sync_status_copy.rows_are_english_in_every_language") {
  using copy::CopyId;
  using copy::Language;
  for (const CopyId id : {CopyId::status_synced, CopyId::status_waiting, CopyId::status_offline,
                          CopyId::status_sync_stopped, CopyId::sync_not_paired, CopyId::sync_paired,
                          CopyId::sync_waiting, CopyId::sync_unreachable, CopyId::sync_refused,
                          CopyId::sync_journal_full, CopyId::sync_synced_at, CopyId::sync_synced}) {
    CHECK(copy::get_copy(id, Language::sv) == copy::get_copy(id, Language::en));
    CHECK(copy::get_copy(id, Language::zh_hk) == copy::get_copy(id, Language::en));
  }
}
