#include "journal/model/record_line.h"

#include <array>
#include <cmath>
#include <optional>

#include "shared/model/json.h"

namespace journal {
namespace {

constexpr size_t kCrcLength = 8;
constexpr double kMaxTimeMs = 253402300799999.0;    // the last millisecond of year 9999: month names have 4 digits
constexpr double kMaxSeq = 9007199254740992.0;      // 2^53: a JSON number is a double

constexpr std::array<uint32_t, 256> make_crc_table() {
  std::array<uint32_t, 256> table{};
  for (uint32_t i = 0; i < table.size(); ++i) {
    uint32_t value = i;
    for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ ((value & 1U) != 0 ? 0xEDB88320U : 0U);
    table[i] = value;
  }
  return table;
}

constexpr std::array<uint32_t, 256> kCrcTable = make_crc_table();

std::string to_crc_text(uint32_t crc) {
  std::string text(kCrcLength, '0');
  for (size_t i = kCrcLength; i-- > 0; crc >>= 4) text[i] = "0123456789abcdef"[crc & 0x0FU];
  return text;
}

std::string to_json_string(std::string_view value) {
  const shared::Json node{cJSON_CreateString(std::string(value).c_str())};
  return node ? shared::to_json_text(*node) : std::string{"\"\""};
}

// A whole number in 0…max, or nothing.
std::optional<double> get_count(const cJSON* object, const char* key, double max) {
  const auto value = shared::get_json_number(object, key);
  if (!value || !(*value >= 0 && *value <= max) || std::floor(*value) != *value) return std::nullopt;
  return value;
}

std::optional<RecordId> get_id(const cJSON* object, const char* key) {
  const auto hex = shared::get_json_string(object, key);
  return hex ? RecordId::parse_hex(*hex) : std::nullopt;
}

}  // namespace

uint32_t crc32(std::string_view bytes) {
  uint32_t crc = 0xFFFFFFFFU;
  for (const char byte : bytes) crc = (crc >> 8) ^ kCrcTable[(crc ^ static_cast<uint8_t>(byte)) & 0xFFU];
  return ~crc;
}

std::string encode_record_json(const Record& record) {
  const std::string_view kind_name =
      record.kind == RecordKind::other ? std::string_view{record.kind_name} : to_kind_name(record.kind);
  std::string line = R"({"id":")" + record.id.to_hex() + R"(","kind":)" + to_json_string(kind_name);
  line += R"(,"changed_at_ms":)" + std::to_string(record.changed_at_ms);
  line += R"(,"approx":)";
  line += record.is_approx ? "true" : "false";
  line += R"(,"writer":")" + record.writer.to_hex() + '"';
  if (record.seq != 0) line += R"(,"seq":)" + std::to_string(record.seq);
  line += R"(,"hidden":)";
  line += record.is_hidden ? "true" : "false";
  line += R"(,"data":)" + record.data + '}';
  return line;
}

std::string encode_record_line(const Record& record) {
  std::string line = encode_record_json(record);
  const uint32_t crc = crc32(line);
  line += ' ';
  line += to_crc_text(crc);
  line += '\n';
  return line;
}

shared::Result<Record> decode_record_line(std::string_view line) {
  if (line.size() <= kCrcLength + 1) return std::unexpected(shared::Error::protocol_invalid);
  const size_t json_length = line.size() - kCrcLength - 1;
  const std::string_view text = line.substr(0, json_length);
  if (line[json_length] != ' ' || line.substr(json_length + 1) != to_crc_text(crc32(text))) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  return decode_record_json(text);
}

shared::Result<Record> decode_record_json(std::string_view text) {
  const auto invalid = std::unexpected(shared::Error::protocol_invalid);
  const auto json = shared::parse_json(text);
  if (!json || !cJSON_IsObject(json->get())) return invalid;
  const cJSON* object = json->get();

  const auto id = get_id(object, "id");
  const auto kind_name = shared::get_json_string(object, "kind");
  const auto changed_at_ms = get_count(object, "changed_at_ms", kMaxTimeMs);
  const auto is_approx = shared::get_json_bool(object, "approx");
  const auto writer = get_id(object, "writer");
  const auto is_hidden = shared::get_json_bool(object, "hidden");
  const cJSON* data = cJSON_GetObjectItemCaseSensitive(object, "data");
  if (!id || !kind_name || kind_name->empty() || !changed_at_ms || !is_approx || !writer || !is_hidden ||
      !cJSON_IsObject(data)) {
    return invalid;
  }
  std::optional<double> seq = 0.0;
  if (cJSON_GetObjectItemCaseSensitive(object, "seq") != nullptr) seq = get_count(object, "seq", kMaxSeq);
  if (!seq) return invalid;

  Record record;
  record.id = *id;
  record.kind = parse_kind_name(*kind_name);
  record.kind_name = *kind_name;
  record.changed_at_ms = static_cast<int64_t>(*changed_at_ms);
  record.is_approx = *is_approx;
  record.writer = *writer;
  record.seq = static_cast<uint64_t>(*seq);
  record.is_hidden = *is_hidden;
  record.data = shared::to_json_text(*data);
  if (record.data.empty()) return invalid;  // out of memory
  return record;
}

}  // namespace journal
