#include "journal/model/record_data.h"

#include <cmath>
#include <limits>
#include <utility>

namespace journal {
namespace {

constexpr double kMaxWhole = 9007199254740992.0;  // 2^53: a JSON number is a double

}  // namespace

std::optional<int64_t> to_whole(const cJSON& node) {
  if (!cJSON_IsNumber(&node)) return std::nullopt;
  const double value = node.valuedouble;
  if (!(std::fabs(value) <= kMaxWhole) || std::floor(value) != value) return std::nullopt;
  return static_cast<int64_t>(value);
}

shared::Result<DataReader> DataReader::open(const Record& record, RecordKind kind) {
  auto json = shared::parse_json(record.data);
  if (record.kind != kind || !json || !cJSON_IsObject(json->get())) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  return DataReader{std::move(*json)};
}

shared::Json DataReader::take(const char* key) {
  shared::Json first{cJSON_DetachItemFromObjectCaseSensitive(object_.get(), key)};
  // A repeated key would otherwise stay behind as an unknown one.
  while (cJSON_GetObjectItemCaseSensitive(object_.get(), key) != nullptr) {
    cJSON_DeleteItemFromObjectCaseSensitive(object_.get(), key);
  }
  return first;
}

std::optional<std::string> DataReader::take_string(const char* key) {
  const auto item = take(key);
  if (!cJSON_IsString(item.get())) return std::nullopt;
  return std::string{item->valuestring};
}

std::optional<int64_t> DataReader::take_whole(const char* key) {
  const auto item = take(key);
  return item ? to_whole(*item) : std::nullopt;
}

std::optional<int32_t> DataReader::take_int(const char* key) {
  const auto value = take_whole(key);
  if (!value || *value < std::numeric_limits<int32_t>::min() || *value > std::numeric_limits<int32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<int32_t>(*value);
}

std::optional<RecordId> DataReader::take_id(const char* key) {
  const auto hex = take_string(key);
  return hex ? RecordId::parse_hex(*hex) : std::nullopt;
}

std::optional<bool> DataReader::take_bool(const char* key) {
  const auto item = take(key);
  if (!cJSON_IsBool(item.get())) return std::nullopt;
  return cJSON_IsTrue(item.get()) != 0;
}

std::string DataReader::take_rest() const { return shared::to_json_text(*object_); }

DataWriter::DataWriter() : object_(cJSON_CreateObject()), is_complete_(object_ != nullptr) {}

void DataWriter::add(const char* key, shared::Json value) {
  if (!value || !cJSON_AddItemToObject(object_.get(), key, value.get())) {
    is_complete_ = false;
    return;
  }
  static_cast<void>(value.release());  // the object owns it now
}

void DataWriter::add_string(const char* key, std::string_view value) {
  add(key, shared::Json{cJSON_CreateString(std::string(value).c_str())});
}

void DataWriter::add_text_or_null(const char* key, std::string_view value) {
  if (value.empty()) {
    add(key, shared::Json{cJSON_CreateNull()});
  } else {
    add_string(key, value);
  }
}

void DataWriter::add_int(const char* key, int64_t value) {
  add(key, shared::Json{cJSON_CreateNumber(static_cast<double>(value))});
}

void DataWriter::add_bool(const char* key, bool value) { add(key, shared::Json{cJSON_CreateBool(value)}); }

void DataWriter::add_id(const char* key, const std::optional<RecordId>& id) {
  add_text_or_null(key, id ? id->to_hex() : std::string{});
}

std::string DataWriter::finish(std::string_view other_keys) {
  auto others = shared::parse_json(other_keys);
  if (!is_complete_ || !others || !cJSON_IsObject(others->get())) return {};
  while (cJSON* item = (*others)->child) {
    shared::Json detached{cJSON_DetachItemViaPointer(others->get(), item)};
    const std::string key = detached->string;
    if (cJSON_GetObjectItemCaseSensitive(object_.get(), key.c_str()) == nullptr) add(key.c_str(), std::move(detached));
  }
  return is_complete_ ? shared::to_json_text(*object_) : std::string{};
}

}  // namespace journal
