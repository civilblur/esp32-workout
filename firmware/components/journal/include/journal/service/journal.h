#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "journal/model/record.h"
#include "journal/model/sync_marks.h"
#include "journal/port/journal_files.h"
#include "shared/model/error.h"

namespace journal {

// The durable record store: `meta.json` and one append-only file of record lines per month (`YYYY-MM.jl`). It never
// deletes or rewrites a line it has confirmed; it only cuts a torn tail and the bytes of a failed append.
// "Own" records are those this journal wrote: its writer id and a seq above 0.
//
// Not thread-safe. Once a WorkerJournalWriter exists, its task writes what append and write_sync_marks change, and the
// main loop never calls Journal's getters: it uses the writer's cached values (JournalWriter). Only the start reads
// them, before any append, and open is called only while none is queued. make_record_id is safe: all it shares with
// that task is the atomic id counter.
class Journal {
 public:
  Journal(JournalFiles& files, bool is_read_only);

  // Reads the journal and hands every valid record to on_record, in file order; a new journal gets make_writer_id().
  // Call once. On an error the journal stays unavailable.
  shared::Result<void> open(const std::function<WriterId()>& make_writer_id,
                            const std::function<void(const Record&)>& on_record);

  // Fills writer and seq into the records (AppendKind::pulled: keeps their writer and takes only seq 0) and writes
  // them as one write; ok means they are on flash.
  // unsupported: the journal is not writable. storage_full: it would eat into the reserve. input_invalid: a record
  // that would not read back, one with a nil id, or a pulled one whose id has this writer's prefix and a counter never
  // issued here. storage_failed: the write failed and was cut off again.
  shared::Result<std::vector<Record>> append(std::vector<Record> records, AppendKind kind);

  // The writer id's first 8 bytes, then a counter. May run while another task appends or writes the marks. Past
  // kMaxIdCounter it gives the nil id, which append refuses.
  RecordId make_record_id();

  SyncMarks get_sync_marks() const { return {acked_seq_, db_id_, pull_cursor_}; }
  // ok means they are on flash. unsupported: the journal is not writable. input_invalid: an ack past the last seq, a
  // negative cursor or a database id that is none. storage_failed: the old marks stay.
  shared::Result<void> write_sync_marks(const SyncMarks& marks);

  // Own records with seq > after_seq, the max_count with the smallest seq, in seq order. Never a partial answer: a
  // month file it needs that can't be read is storage_failed. A damaged line is skipped. unsupported: the journal is
  // unavailable.
  shared::Result<std::vector<Record>> read_outbox(uint64_t after_seq, size_t max_count) const;

  JournalStatus get_status() const { return status_; }
  WriterId get_writer() const { return writer_; }
  uint64_t get_last_seq() const { return last_seq_; }
  uint64_t get_acked_seq() const { return acked_seq_; }
  int32_t get_skipped_line_count() const { return skipped_line_count_; }
  int64_t get_newest_change_ms() const { return newest_change_ms_; }  // 0 when empty

 private:
  // The smallest and largest own seq in a month file; 0: none.
  struct SeqRange {
    uint64_t min = 0;
    uint64_t max = 0;

    void add(uint64_t seq);
  };

  shared::Result<void> write_meta(const SyncMarks& marks);
  void refresh_usage();
  void set_usage(const Usage& usage);

  JournalFiles& files_;
  const bool is_read_only_;
  JournalStatus status_;
  WriterId writer_;
  uint64_t last_seq_ = 0;
  uint64_t acked_seq_ = 0;
  std::string db_id_;
  int64_t pull_cursor_ = 0;
  std::atomic<uint64_t> id_counter_ = 0;
  int32_t skipped_line_count_ = 0;
  int64_t newest_change_ms_ = 0;  // of own records: it is the floor for this device's approximate times
  std::map<std::string, SeqRange, std::less<>> file_seqs_;  // month files with own records
  std::map<std::string, size_t, std::less<>> file_sizes_;  // month files: the bytes of their complete lines
};

}  // namespace journal
