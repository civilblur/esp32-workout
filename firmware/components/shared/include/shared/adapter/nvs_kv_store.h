#pragma once
// KvStore over one NVS namespace (design "Storage: NVS schema"). Device only. Keys and namespaces are at most 15
// characters. Copied from esp32-music-display's shared/adapter/nvs_kv_store.cpp, plus erase_all_keys.
#include <string>
#include <string_view>

#include "shared/port/kv_store.h"

namespace shared {

// nvs_flash_init on the default nvs partition, once, before any NvsKvStore is used. A partition it cannot read
// (ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NEW_VERSION_FOUND: a new partition table, a newer NVS format) is erased and
// initialised again, logged `nvs: erased and re-initialised (new partition table)`. storage_failed when it still fails.
// may_erase false (a safe start): nothing is erased; such a partition stays unusable for this run, logged
// `nvs: unreadable, not erased (safe start)`, and storage_failed.
Result<void> start_nvs(bool may_erase);

class NvsKvStore final : public KvStore {
 public:
  explicit NvsKvStore(const char* name_space);

  // Each call opens the namespace and closes it again. input_invalid for a key or namespace over 15 characters.
  Result<std::string> read_string(std::string_view key) const override;
  // The same value again writes nothing: flash is worn only by changes.
  Result<void> write_string(std::string_view key, std::string_view value) override;
  Result<void> erase_key(std::string_view key) override;
  // A namespace never written, or holding no key, is left as it is (nothing written).
  Result<void> erase_all_keys() override;
  bool is_empty() const override;  // never written, or no key in it; false when NVS can't be read

 private:
  std::string name_space_;
};

}  // namespace shared
