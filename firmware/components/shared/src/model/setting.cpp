// Copied from esp32-music-display components/shared/src/model/setting.cpp at 63816ace; changed: nothing.
#include "shared/model/setting.h"

#include <charconv>

namespace shared {

std::string encode_setting_value(bool value) { return value ? "1" : "0"; }

std::string encode_setting_value(int32_t value) { return std::to_string(value); }

std::string encode_setting_value(const std::string& value) { return value; }

Result<bool> parse_setting_value(std::string_view text, const Setting<bool>& /*setting*/) {
  if (text == "1" || text == "0") {
    return text == "1";
  }
  return std::unexpected(Error::input_invalid);
}

Result<int32_t> parse_setting_value(std::string_view text, const Setting<int32_t>& /*setting*/) {
  int32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) {
    return std::unexpected(Error::input_invalid);
  }
  return value;
}

Result<std::string> parse_setting_value(std::string_view text, const Setting<std::string>& /*setting*/) {
  return std::string{text};
}

}  // namespace shared
