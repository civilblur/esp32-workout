#pragma once
// The journal's LittleFS on the `journal` partition (partitions.csv), mounted at /journal. Device only.
#include <string>

#include "journal/model/record.h"

namespace journal {

inline constexpr const char* kJournalPartitionLabel = "journal";
inline constexpr const char* kJournalBasePath = "/journal";

struct JournalMount {
  JournalState state = JournalState::unavailable;  // ok or unavailable
  std::string reason;                              // why it is unavailable
};

// Call once per start. A partition that does not mount is formatted only when its first two blocks are blank and
// may_format (false in a safe start: nothing is written); otherwise it is left as it is and the reason is logged.
JournalMount mount_journal(bool may_format);

}  // namespace journal
