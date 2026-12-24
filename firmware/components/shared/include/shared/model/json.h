#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "cJSON.h"
#include "shared/model/error.h"

namespace shared {

struct JsonDeleter {
  void operator()(cJSON* node) const;
};

// An owned cJSON tree.
using Json = std::unique_ptr<cJSON, JsonDeleter>;

// cJSON recurses once per level (parse, then delete). Its default limit, 1000 levels, would overflow the 12 KB HTTP
// worker and the 16 KB main loop on a reply or a phone POST of `[[[[…`. SL's deepest reply (trips) is 11 levels and
// the phone's 3, so 32 keeps a wide margin and bounds the recursion to a few KB. Every build sets CJSON_NESTING_LIMIT
// to this (the firmware's root CMakeLists.txt, tests/host, sim, tools/fuzz.sh); json.cpp checks it.
inline constexpr int kJsonNestingLimit = 32;

// Text → tree. protocol_invalid on malformed JSON, and on nesting deeper than kJsonNestingLimit.
Result<Json> parse_json(std::string_view text);

// The string member `key` of `object`; nullopt when absent, not a string, or `object` is null.
std::optional<std::string> get_json_string(const cJSON* object, const char* key);

// The number member `key` of `object`; nullopt when absent, not a number, or `object` is null.
std::optional<double> get_json_number(const cJSON* object, const char* key);

// The boolean member `key` of `object`; nullopt when absent, not a boolean, or `object` is null.
std::optional<bool> get_json_bool(const cJSON* object, const char* key);

// The array member `key` of `object`; nullptr when absent, not an array, or `object` is null.
const cJSON* get_json_array(const cJSON* object, const char* key);

// Tree → unformatted text.
std::string to_json_text(const cJSON& node);

}  // namespace shared
