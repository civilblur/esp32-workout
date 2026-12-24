#include "shared/service/read_only_kv_store.h"

namespace shared {

Result<void> ReadOnlyKvStore::write_string(std::string_view, std::string_view) {
  return std::unexpected(Error::unsupported);
}

Result<void> ReadOnlyKvStore::erase_key(std::string_view) { return std::unexpected(Error::unsupported); }

Result<void> ReadOnlyKvStore::erase_all_keys() { return std::unexpected(Error::unsupported); }

}  // namespace shared
