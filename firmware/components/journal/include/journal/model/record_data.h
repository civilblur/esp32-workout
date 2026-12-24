#pragma once
// What the slices' codecs share: reading and writing a record's `data` object.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "journal/model/record.h"
#include "shared/model/json.h"

namespace journal {

// The node's number when it is a whole one within +-2^53, the one rule every codec reads numbers by.
std::optional<int64_t> to_whole(const cJSON& node);

// A record's data, read key by key. Whatever was never taken is returned by take_rest(), so a key this firmware doesn't
// know survives a device edit. Every take_* removes the key and gives nothing when it is absent or of the wrong type.
class DataReader {
 public:
  // protocol_invalid when the record is of another kind or its data is not a JSON object.
  static shared::Result<DataReader> open(const Record& record, RecordKind kind);

  shared::Json take(const char* key);  // null when absent
  std::optional<std::string> take_string(const char* key);
  std::optional<int64_t> take_whole(const char* key);  // a whole number within +-2^53
  std::optional<int32_t> take_int(const char* key);
  std::optional<RecordId> take_id(const char* key);
  std::optional<bool> take_bool(const char* key);
  std::string take_rest() const;  // the keys left, as a JSON object

 private:
  explicit DataReader(shared::Json object) : object_(std::move(object)) {}
  shared::Json object_;
};

// Builds a data object, keys in the order added.
class DataWriter {
 public:
  DataWriter();
  void add(const char* key, shared::Json value);
  void add_string(const char* key, std::string_view value);
  void add_text_or_null(const char* key, std::string_view value);  // empty: null
  void add_int(const char* key, int64_t value);
  void add_bool(const char* key, bool value);
  void add_id(const char* key, const std::optional<RecordId>& id);  // none: null
  // The text, with the keys of `other_keys` (a JSON object) written after the added ones; a key already added is not
  // written twice. Empty when memory ran out, which Journal::append refuses.
  std::string finish(std::string_view other_keys = "{}");

 private:
  shared::Json object_;
  bool is_complete_ = true;
};

}  // namespace journal
