#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "journal/model/record.h"
#include "shared/model/error.h"

namespace journal {

// How the app writes to the journal.
class JournalWriter {
 public:
  virtual ~JournalWriter() = default;
  // on_done gets the records as written, or the error (Journal::append). It always runs later, as a main-loop job.
  virtual void append(std::vector<Record> records, AppendKind kind,
                      std::function<void(shared::Result<std::vector<Record>>)> on_done) = 0;
  virtual RecordId make_record_id() = 0;
  // The journal's values as of the last append whose on_done has run (or of the open). The app reads them here, never
  // from the Journal (journal.h).
  virtual JournalStatus get_status() const = 0;
  virtual uint64_t get_last_seq() const = 0;
  virtual int64_t get_newest_change_ms() const = 0;  // 0 when empty
  virtual bool is_busy() const = 0;  // an append's on_done has not run yet
};

}  // namespace journal
