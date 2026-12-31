#include "sync/model/sync_wire.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "journal/model/record_line.h"
#include "journal/model/sync_marks.h"
#include "shared/model/json.h"

namespace server_sync {
namespace {

constexpr int64_t kMaxExactNumber = int64_t{1} << 53;  // a JSON number is a double
constexpr int64_t kMaxInt32 = std::numeric_limits<int32_t>::max();
constexpr size_t kTokenLength = 64;

std::unexpected<shared::Error> make_invalid() { return std::unexpected(shared::Error::protocol_invalid); }

shared::Result<shared::Json> parse_object(std::string_view body) {
  auto json = shared::parse_json(body);
  if (!json || !cJSON_IsObject(json->get())) return make_invalid();
  return json;
}

// A whole number in 0…max, or nothing.
std::optional<int64_t> get_count(const cJSON* object, const char* key, int64_t max = kMaxExactNumber) {
  const auto value = shared::get_json_number(object, key);
  if (!value || !(*value >= 0 && *value <= static_cast<double>(max)) || std::floor(*value) != *value) {
    return std::nullopt;
  }
  return static_cast<int64_t>(*value);
}

// "" when the reply has none; nothing when what it has is no database id.
std::optional<std::string> get_db_id(const cJSON* object) {
  if (cJSON_GetObjectItemCaseSensitive(object, "db_id") == nullptr) return std::string{};
  auto db_id = shared::get_json_string(object, "db_id");
  if (!db_id || !journal::is_db_id(*db_id)) return std::nullopt;
  return db_id;
}

std::string to_object_text(const shared::Json& object) { return object ? shared::to_json_text(*object) : std::string{}; }

}  // namespace

std::string encode_push_body(const journal::WriterId& writer, int64_t sent_at_ms,
                             std::span<const journal::Record> records) {
  std::string body = R"({"writer":")" + writer.to_hex() + R"(","sent_at_ms":)" + std::to_string(sent_at_ms);
  body += R"(,"records":[)";
  for (size_t i = 0; i < records.size(); ++i) {
    if (i > 0) body += ',';
    body += journal::encode_record_json(records[i]);
  }
  body += "]}";
  return body;
}

shared::Result<PushReply> parse_push_reply(std::string_view body) {
  const auto json = parse_object(body);
  if (!json) return make_invalid();
  const cJSON* object = json->get();

  const auto acked_seq = get_count(object, "acked_seq");
  const auto stored = get_count(object, "stored", kMaxInt32);
  const auto kept = get_count(object, "kept", kMaxInt32);
  const auto future = get_count(object, "future", kMaxInt32);
  const auto server_time_ms = get_count(object, "server_time_ms");
  auto db_id = get_db_id(object);
  if (!acked_seq || !stored || !kept || !future || !server_time_ms || !db_id) return make_invalid();
  std::optional<int64_t> change_no;
  if (cJSON_GetObjectItemCaseSensitive(object, "change_no") != nullptr) {
    change_no = get_count(object, "change_no");
    if (!change_no) return make_invalid();
  }

  return PushReply{static_cast<uint64_t>(*acked_seq), static_cast<int32_t>(*stored), static_cast<int32_t>(*kept),
                   static_cast<int32_t>(*future),     *server_time_ms,               std::move(*db_id),
                   change_no};
}

shared::Result<ChangesPage> parse_changes_reply(std::string_view body) {
  const auto json = parse_object(body);
  if (!json) return make_invalid();
  const cJSON* object = json->get();

  const cJSON* records = shared::get_json_array(object, "records");
  const auto next = get_count(object, "next");
  const auto more = shared::get_json_bool(object, "more");
  auto db_id = get_db_id(object);
  if (records == nullptr || !next || !more || !db_id) return make_invalid();

  ChangesPage page;
  page.next = *next;
  page.more = *more;
  page.db_id = std::move(*db_id);
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, records) {
    auto record = journal::decode_record_json(shared::to_json_text(*item));
    // The journal refuses the all-zero id, and with it the whole append, on every retry.
    if (!record || record->id == journal::RecordId{}) {
      ++page.skipped_count;
      continue;
    }
    record->seq = 0;
    page.records.push_back(std::move(*record));
  }
  return page;
}

std::optional<ApiErrorBody> parse_api_error(std::string_view body) {
  const auto json = parse_object(body);
  if (!json) return std::nullopt;
  const cJSON* object = json->get();
  auto error = shared::get_json_string(object, "error");
  if (!error) return std::nullopt;

  ApiErrorBody fault;
  fault.error = std::move(*error);
  fault.detail = shared::get_json_string(object, "detail").value_or("");
  if (const auto index = get_count(object, "index", kMaxInt32)) fault.index = static_cast<int32_t>(*index);
  return fault;
}

std::string encode_pair_body(std::string_view code, std::string_view name) {
  const shared::Json object{cJSON_CreateObject()};
  if (object) {
    cJSON_AddStringToObject(object.get(), "code", std::string(code).c_str());
    cJSON_AddStringToObject(object.get(), "name", std::string(name).c_str());
  }
  return to_object_text(object);
}

shared::Result<PairReply> parse_pair_reply(std::string_view body) {
  const auto json = parse_object(body);
  if (!json) return make_invalid();
  auto token = shared::get_json_string(json->get(), "token");
  const auto device_id = get_count(json->get(), "device_id");
  if (!token || token->size() != kTokenLength || token->find_first_not_of("0123456789abcdef") != std::string::npos ||
      !device_id) {
    return make_invalid();
  }
  return PairReply{std::move(*token), *device_id};
}

std::string make_changes_path(int64_t since, int32_t limit, const journal::WriterId& exclude_writer) {
  return "/api/v1/changes?since=" + std::to_string(since) + "&limit=" + std::to_string(limit) +
         "&exclude_writer=" + exclude_writer.to_hex();
}

}  // namespace server_sync
