#pragma once
// The write guard every versioned store shares: a value is written only when it changed, never over a value of a
// newer format (the store turns read-only instead), and never past the NVS string limit.
#include <cstddef>
#include <string_view>

#include "shared/model/error.h"
#include "shared/port/kv_store.h"

namespace shared {

inline constexpr size_t kMaxStoreValueBytes = 3500;  // an NVS string must stay under 4000 bytes

// Whether the text is a JSON object whose "v" is above `known_version`.
bool has_newer_version(std::string_view text, int known_version = 1);

// unsupported when is_read_only; too_large past kMaxStoreValueBytes; newer_format (and is_read_only becomes true) when
// the key holds a newer value; no write when the key already holds the value.
Result<void> write_if_changed(KvStore& store, bool& is_read_only, std::string_view key, std::string_view value,
                              int known_version = 1);

}  // namespace shared
