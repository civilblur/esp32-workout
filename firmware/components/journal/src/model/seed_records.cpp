#include "journal/model/seed_records.h"

#include <string_view>

#include "journal/model/record_line.h"

namespace journal {
namespace {

constexpr std::string_view kSeedRecords[] = {
#define SEED_RECORD(json) json,
#include "journal/model/seed_records.inc"
#undef SEED_RECORD
};

}  // namespace

std::vector<Record> get_seed_records() {
  std::vector<Record> records;
  records.reserve(std::size(kSeedRecords));
  for (const std::string_view text : kSeedRecords) {
    if (auto record = decode_record_json(text)) records.push_back(std::move(*record));
  }
  return records;
}

}  // namespace journal
