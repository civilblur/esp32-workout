// Copied from esp32-music-display components/shared/include/shared/model/setting.h at 63816ace; changed: nothing.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "shared/model/error.h"
#include "shared/port/kv_store.h"

namespace shared {

// One typed stored value with a default, declared by its slice in `model/<slice>_settings.h`.
template <class T>
struct Setting {
  std::string_view key;
  T default_value;
};

// Value ↔ stored text. A slice adds an enum by declaring both overloads in the enum's namespace:
//   std::string encode_setting_value(MyEnum value);
//   shared::Result<MyEnum> parse_setting_value(std::string_view text, const shared::Setting<MyEnum>& setting);
std::string encode_setting_value(bool value);  // "1" | "0"
std::string encode_setting_value(int32_t value);
std::string encode_setting_value(const std::string& value);
Result<bool> parse_setting_value(std::string_view text, const Setting<bool>& setting);  // input_invalid when not 0/1
Result<int32_t> parse_setting_value(std::string_view text, const Setting<int32_t>& setting);
Result<std::string> parse_setting_value(std::string_view text, const Setting<std::string>& setting);

inline constexpr std::string_view kSchemaKey = "schema";

// Typed settings over one slice's KvStore namespace. Missing or unreadable values read as the default.
class SettingsStore {
 public:
  explicit SettingsStore(KvStore& store) : store_(store) {}

  template <class T>
  T read_setting(const Setting<T>& setting) const {
    const Result<std::string> text = store_.read_string(setting.key);
    if (!text) {
      return setting.default_value;
    }
    Result<T> value = parse_setting_value(*text, setting);
    return value ? std::move(*value) : setting.default_value;
  }

  template <class T>
  Result<void> write_setting(const Setting<T>& setting, const T& value) {
    Result<void> written = store_.write_string(setting.key, encode_setting_value(value));
    if (written && on_setting_changed) {
      on_setting_changed(setting.key);
    }
    return written;
  }

  int32_t read_schema_version() const { return read_setting(Setting<int32_t>{kSchemaKey, 0}); }  // 0 when unset
  Result<void> write_schema_version(int32_t version) { return write_setting(Setting<int32_t>{kSchemaKey, 0}, version); }

  std::function<void(std::string_view key)> on_setting_changed;  // after each successful write

 private:
  KvStore& store_;
};

}  // namespace shared
