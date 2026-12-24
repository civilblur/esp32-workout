#include "shared/model/json.h"

#include <cstdlib>

static_assert(CJSON_NESTING_LIMIT == shared::kJsonNestingLimit, "build cJSON with CJSON_NESTING_LIMIT=32 (json.h)");

namespace shared {

void JsonDeleter::operator()(cJSON* node) const { cJSON_Delete(node); }

Result<Json> parse_json(std::string_view text) {
  const char* parse_end = nullptr;
  Json json{cJSON_ParseWithLengthOpts(text.data(), text.size(), &parse_end, false)};
  if (!json) {
    return std::unexpected(Error::protocol_invalid);
  }
  // cJSON's own require_null_terminated needs a terminator inside the length; check the tail here instead.
  const char* const text_end = text.data() + text.size();
  while (parse_end < text_end && (*parse_end == ' ' || *parse_end == '\t' || *parse_end == '\n' || *parse_end == '\r')) {
    ++parse_end;
  }
  if (parse_end != text_end) {
    return std::unexpected(Error::protocol_invalid);
  }
  return json;
}

std::optional<std::string> get_json_string(const cJSON* object, const char* key) {
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (!cJSON_IsString(item) || item->valuestring == nullptr) {
    return std::nullopt;
  }
  return std::string{item->valuestring};
}

std::optional<double> get_json_number(const cJSON* object, const char* key) {
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (!cJSON_IsNumber(item)) {
    return std::nullopt;
  }
  return item->valuedouble;
}

std::optional<bool> get_json_bool(const cJSON* object, const char* key) {
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (!cJSON_IsBool(item)) {
    return std::nullopt;
  }
  return cJSON_IsTrue(item) != 0;
}

const cJSON* get_json_array(const cJSON* object, const char* key) {
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
  return cJSON_IsArray(item) ? item : nullptr;
}

std::string to_json_text(const cJSON& node) {
  char* printed = cJSON_PrintUnformatted(&node);
  if (printed == nullptr) {
    return {};
  }
  std::string text{printed};
  cJSON_free(printed);
  return text;
}

}  // namespace shared
