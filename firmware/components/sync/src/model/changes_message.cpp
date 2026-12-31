#include "sync/model/changes_message.h"

#include <cmath>
#include <limits>

#include "shared/model/json.h"

namespace server_sync {
namespace {

constexpr int64_t kMaxExactNumber = int64_t{1} << 53;  // a JSON number is a double

// A whole number in min…2^53, or nothing.
std::optional<int64_t> get_whole(const cJSON* object, const char* key, int64_t min) {
  const auto value = shared::get_json_number(object, key);
  if (!value || !(*value >= static_cast<double>(min) && *value <= static_cast<double>(kMaxExactNumber)) ||
      std::floor(*value) != *value) {
    return std::nullopt;
  }
  return static_cast<int64_t>(*value);
}

std::optional<journal::RecordId> get_id(const cJSON* object, const char* key) {
  const auto text = shared::get_json_string(object, key);
  return text ? journal::RecordId::parse_hex(*text) : std::nullopt;
}

// A whole number within +-2^53.
std::optional<int64_t> get_signed(const cJSON* object, const char* key) {
  return get_whole(object, key, -kMaxExactNumber);
}

bool is_null(const cJSON* object, const char* key) { return cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(object, key)); }

std::optional<session::LiveState::Session> parse_session(const cJSON* object) {
  if (!cJSON_IsObject(object)) return std::nullopt;
  session::LiveState::Session out;
  const auto id = get_id(object, "id");
  const cJSON* twins = shared::get_json_array(object, "twins");
  const auto started = get_signed(object, "started_at_ms");
  const auto ends = get_signed(object, "ends_at_ms");
  const cJSON* last = cJSON_GetObjectItemCaseSensitive(object, "last_set");
  if (!id || twins == nullptr || !started || !ends || !cJSON_IsObject(last)) return std::nullopt;
  out.id = *id;
  out.started_at_ms = *started;
  out.ends_at_ms = *ends;
  const cJSON* twin = nullptr;
  cJSON_ArrayForEach(twin, twins) {
    const auto twin_id = cJSON_IsString(twin) ? journal::RecordId::parse_hex(twin->valuestring) : std::nullopt;
    if (!twin_id || out.twins.size() == session::kMaxTwins) return std::nullopt;
    out.twins.push_back(*twin_id);
  }
  if (!is_null(object, "routine_id")) {
    out.routine_id = get_id(object, "routine_id");
    if (!out.routine_id) return std::nullopt;
  }
  if (!is_null(object, "variant")) {
    const auto variant = get_whole(object, "variant", 1);
    if (!variant || *variant > std::numeric_limits<int32_t>::max()) return std::nullopt;
    out.variant_index = static_cast<int32_t>(*variant - 1);
  }
  const auto last_id = get_id(last, "id");
  const auto last_exercise = get_id(last, "exercise_id");
  const auto last_at = get_signed(last, "logged_at_ms");
  if (!last_id || !last_exercise || !last_at) return std::nullopt;
  out.last_set_id = *last_id;
  out.last_exercise_id = *last_exercise;
  out.last_logged_at_ms = *last_at;
  if (!is_null(object, "rest")) {
    const cJSON* rest = cJSON_GetObjectItemCaseSensitive(object, "rest");
    const auto set_id = cJSON_IsObject(rest) ? get_id(rest, "set_id") : std::nullopt;
    const auto rest_end = cJSON_IsObject(rest) ? get_signed(rest, "ends_at_ms") : std::nullopt;
    const auto total = cJSON_IsObject(rest) ? get_whole(rest, "total_ms", 0) : std::nullopt;
    if (!set_id || !rest_end || !total) return std::nullopt;
    out.rest_set_id = *set_id;
    out.rest_ends_at_ms = *rest_end;
    out.rest_total_ms = *total;
  }
  if (!is_null(object, "next")) {
    const cJSON* next = cJSON_GetObjectItemCaseSensitive(object, "next");
    const auto exercise = cJSON_IsObject(next) ? get_id(next, "exercise_id") : std::nullopt;
    const auto set_no = cJSON_IsObject(next) ? get_whole(next, "set_no", 1) : std::nullopt;
    if (!exercise || !set_no || *set_no > std::numeric_limits<int32_t>::max()) return std::nullopt;
    out.next_exercise_id = *exercise;
    out.next_set_no = static_cast<int32_t>(*set_no);
  }
  return out;
}

}  // namespace

std::optional<session::LiveState> parse_live_message(std::string_view text) {
  if (text.size() > kLiveMessageMaxBytes) return std::nullopt;
  const auto json = shared::parse_json(text);
  if (!json || !cJSON_IsObject(json->get())) return std::nullopt;
  const cJSON* object = json->get();
  if (shared::get_json_string(object, "type") != "live") return std::nullopt;
  const auto db_id = shared::get_json_string(object, "db_id");
  const auto change_no = get_whole(object, "change_no", 0);
  if (!db_id || !change_no || !get_whole(object, "server_time_ms", 1)) return std::nullopt;
  session::LiveState live{.db_id = *db_id, .change_no = *change_no, .session = std::nullopt};
  const cJSON* session = cJSON_GetObjectItemCaseSensitive(object, "session");
  if (session == nullptr) return std::nullopt;
  if (!cJSON_IsNull(session)) {
    live.session = parse_session(session);
    if (!live.session) return std::nullopt;
  }
  return live;
}

std::optional<ChangesMessage> parse_changes_message(std::string_view text) {
  if (text.size() > kChangesMessageMaxBytes) return std::nullopt;
  const auto json = shared::parse_json(text);
  if (!json || !cJSON_IsObject(json->get())) return std::nullopt;
  const cJSON* object = json->get();
  if (shared::get_json_string(object, "type") != "changes") return std::nullopt;
  const auto change_no = get_whole(object, "change_no", 0);
  const auto server_time_ms = get_whole(object, "server_time_ms", 1);
  if (!change_no || !server_time_ms) return std::nullopt;
  return ChangesMessage{*change_no, *server_time_ms};
}

}  // namespace server_sync
