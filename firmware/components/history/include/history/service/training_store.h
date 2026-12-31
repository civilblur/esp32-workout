#pragma once
// The training state on the main loop: the seeds and the journal replayed into it, and every write of the app.
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "journal/port/journal_writer.h"
#include "session/model/session_rules.h"
#include "shared/model/error.h"

namespace history {

// The state changes only after the writer says the records are on flash: a set in the state is a saved set.
//
// One write at a time. A write while one is in flight answers busy, and one that names a record that is not there
// answers not_found, both at once, as is a store_pulled with nothing to write; every other answer comes later, as a
// main-loop job. A failed write changes nothing.
// The store and its writer must outlive the jobs.
class TrainingStore {
 public:
  using Done = std::function<void(shared::Result<void>)>;

  explicit TrainingStore(journal::JournalWriter& writer);
  TrainingStore(const TrainingStore&) = delete;
  TrainingStore& operator=(const TrainingStore&) = delete;

  // A seed or a replayed record: kept when it is newer than the kept version (R9). Kind `other` and records their
  // codec refuses are ignored and counted.
  void apply(const journal::Record& record);
  void finish_load();  // puts the sets in order; once, after the replay

  const TrainingState& get_state() const { return state_; }
  journal::JournalStatus get_status() const { return writer_.get_status(); }
  bool is_writing() const { return writer_.is_busy(); }
  int32_t get_ignored_count() const { return ignored_count_; }
  // A new record's id (main loop only): the id source every editor's make_id is bound to.
  journal::RecordId make_record_id() { return writer_.make_record_id(); }

  // Writes the set, with its session when it starts one.
  void log_set(const session::LogSetRequest& request, journal::RecordTime now,
               std::function<void(shared::Result<session::LoggedSet>)> on_done);
  void hide_set(const journal::RecordId& set_id, journal::RecordTime now, Done on_done);  // undo
  void set_session_variant(const journal::RecordId& session_id, int32_t variant_index, journal::RecordTime now,
                           Done on_done);
  // `+1 MIN` (GLOSSARY "Rest change"): one new rest_change record of this device's, for the rest after `set_id`.
  void add_rest_change(const journal::RecordId& session_id, const journal::RecordId& set_id, int32_t add_ms,
                       journal::RecordTime now, Done on_done);
  // Edits. Each record's changed_at_ms and is_approx are its "now"; the store raises the time past the kept version's.
  void save(std::vector<journal::Record> records, Done on_done);

  // Records pulled from the server (sync). Of `records`, those newer (R9) than the kept version are written in one
  // AppendKind::pulled append and applied; of two versions of one id the newer is kept. Kind `other` and records their
  // codec refuses are left out and counted in get_ignored_count() (they never enter the kept versions, so writing
  // them would write them again at every pull). No R9 bump: the times are the server's. on_done gets the count
  // written, or the append's error; a failed append applies nothing. Nothing newer: 0 at once, inside the call, with no
  // journal job (so LOG never greys for it).
  void store_pulled(std::vector<journal::Record> records, std::function<void(shared::Result<int32_t>)> on_done);

  std::function<void()> on_changed;  // after a write is applied, before its on_done
  // After a write of the device's own records is applied (never a pulled one): there is something to send.
  std::function<void()> on_own_write;
  // The same write's records, as written (with their seq), just before on_own_write: the shown live state's pending
  // writes (app::ShownLiveState).
  std::function<void(const std::vector<journal::Record>&)> on_own_records;

 private:
  struct Version {
    int64_t changed_at_ms = 0;
    bool is_approx = false;
    journal::WriterId writer;
  };

  // A new version of a session's record with one thing changed.
  void rewrite_session(const journal::RecordId& session_id, const std::function<void(session::Session&)>& change,
                       journal::RecordTime now, Done on_done);
  bool apply_data(const journal::Record& record);  // false: the codec refused it
  bool is_newer_than_kept(const journal::Record& record) const;
  void put_set(session::LoggedSet set);
  // Stamps the records (R9's bump), appends them and applies what was written.
  void write(std::vector<journal::Record> records, journal::AppendKind kind,
             std::function<void(shared::Result<std::vector<journal::Record>>)> on_done);
  void stamp(std::vector<journal::Record>& records) const;

  journal::JournalWriter& writer_;
  TrainingState state_;
  std::map<journal::RecordId, Version> versions_;
  int32_t ignored_count_ = 0;
  bool is_loaded_ = false;
};

// Applies every seed record (GLOSSARY "Seed record").
void load_seeds(TrainingStore& store);

}  // namespace history
