// Copied from esp32-music-display's shared/adapter/nvs_kv_store.cpp (its read_key_names left out; erase_all_keys
// added) and its main/app_main.cpp start_nvs (logged once, a Result instead of ESP_ERROR_CHECK).
#include "shared/adapter/nvs_kv_store.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace shared {
namespace {

constexpr const char* kLogTag = "nvs";
constexpr size_t kNvsNameMaxChars = 15;  // NVS_KEY_NAME_MAX_SIZE - 1, for keys and namespaces

// An open NVS handle, closed when it goes out of scope.
class NvsHandle {
 public:
  NvsHandle(const std::string& name_space, nvs_open_mode_t mode)
      : result_(nvs_open(name_space.c_str(), mode, &handle_)) {}
  ~NvsHandle() {
    if (result_ == ESP_OK) nvs_close(handle_);
  }
  NvsHandle(const NvsHandle&) = delete;
  NvsHandle& operator=(const NvsHandle&) = delete;

  bool is_open() const { return result_ == ESP_OK; }
  bool is_namespace_missing() const { return result_ == ESP_ERR_NVS_NOT_FOUND; }
  nvs_handle_t get_handle() const { return handle_; }

 private:
  nvs_handle_t handle_ = 0;
  esp_err_t result_;
};

bool is_name_valid(std::string_view name) { return !name.empty() && name.size() <= kNvsNameMaxChars; }

}  // namespace

Result<void> start_nvs(bool may_erase) {
  esp_err_t result = nvs_flash_init();
  if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    // Never on a board whose NVS reads: the saved Wi-Fi and settings stay.
    if (!may_erase) {  // a safe start says the settings are saved: they stay as they are
      ESP_LOGE(kLogTag, "unreadable, not erased (safe start)");
      return std::unexpected(Error::storage_failed);
    }
    if (nvs_flash_erase() != ESP_OK) return std::unexpected(Error::storage_failed);
    result = nvs_flash_init();
    if (result == ESP_OK) ESP_LOGW(kLogTag, "erased and re-initialised (new partition table)");
  }
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "init failed: %s", esp_err_to_name(result));
    return std::unexpected(Error::storage_failed);
  }
  return {};
}

NvsKvStore::NvsKvStore(const char* name_space) : name_space_(name_space) {}

Result<std::string> NvsKvStore::read_string(std::string_view key) const {
  if (!is_name_valid(key) || !is_name_valid(name_space_)) return std::unexpected(Error::input_invalid);
  const NvsHandle handle(name_space_, NVS_READONLY);
  if (handle.is_namespace_missing()) return std::unexpected(Error::not_found);  // nothing written yet
  if (!handle.is_open()) return std::unexpected(Error::storage_failed);
  const std::string key_text(key);
  size_t size_bytes = 0;
  esp_err_t result = nvs_get_str(handle.get_handle(), key_text.c_str(), nullptr, &size_bytes);
  if (result == ESP_ERR_NVS_NOT_FOUND) return std::unexpected(Error::not_found);
  if (result != ESP_OK || size_bytes == 0) return std::unexpected(Error::storage_failed);
  std::string value(size_bytes, '\0');
  result = nvs_get_str(handle.get_handle(), key_text.c_str(), value.data(), &size_bytes);
  if (result != ESP_OK) return std::unexpected(Error::storage_failed);
  value.resize(size_bytes - 1);  // drop the terminating NUL
  return value;
}

Result<void> NvsKvStore::write_string(std::string_view key, std::string_view value) {
  if (!is_name_valid(key) || !is_name_valid(name_space_)) return std::unexpected(Error::input_invalid);
  if (const Result<std::string> stored = read_string(key); stored && *stored == value) return {};
  const NvsHandle handle(name_space_, NVS_READWRITE);
  if (!handle.is_open()) return std::unexpected(Error::storage_failed);
  const std::string key_text(key);
  const std::string value_text(value);
  if (nvs_set_str(handle.get_handle(), key_text.c_str(), value_text.c_str()) != ESP_OK ||
      nvs_commit(handle.get_handle()) != ESP_OK) {
    ESP_LOGW(kLogTag, "write failed: %s/%s", name_space_.c_str(), key_text.c_str());  // never the value
    return std::unexpected(Error::storage_failed);
  }
  return {};
}

Result<void> NvsKvStore::erase_key(std::string_view key) {
  if (!is_name_valid(key) || !is_name_valid(name_space_)) return std::unexpected(Error::input_invalid);
  const NvsHandle handle(name_space_, NVS_READWRITE);
  if (!handle.is_open()) return std::unexpected(Error::storage_failed);
  const esp_err_t result = nvs_erase_key(handle.get_handle(), std::string(key).c_str());
  if (result == ESP_ERR_NVS_NOT_FOUND) return {};  // already absent
  if (result != ESP_OK || nvs_commit(handle.get_handle()) != ESP_OK) return std::unexpected(Error::storage_failed);
  return {};
}

bool NvsKvStore::is_empty() const {
  if (!is_name_valid(name_space_)) return false;
  const NvsHandle reader(name_space_, NVS_READONLY);
  if (reader.is_namespace_missing()) return true;  // never written
  size_t entry_count = 0;
  return reader.is_open() && nvs_get_used_entry_count(reader.get_handle(), &entry_count) == ESP_OK &&
         entry_count == 0;
}

Result<void> NvsKvStore::erase_all_keys() {
  if (!is_name_valid(name_space_)) return std::unexpected(Error::input_invalid);
  if (is_empty()) return {};  // nothing to erase: no flash write
  const NvsHandle handle(name_space_, NVS_READWRITE);
  if (!handle.is_open()) return std::unexpected(Error::storage_failed);
  if (nvs_erase_all(handle.get_handle()) != ESP_OK || nvs_commit(handle.get_handle()) != ESP_OK) {
    ESP_LOGW(kLogTag, "erase failed: %s", name_space_.c_str());
    return std::unexpected(Error::storage_failed);
  }
  return {};
}

}  // namespace shared
