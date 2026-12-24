#include "network/model/device_name.h"

namespace network {

std::string make_default_device_name(std::string_view device_id) {
  return std::string(kDeviceNamePrefix) + std::string(device_id);
}

std::string make_device_name(std::string_view typed) {
  std::string name;
  for (const char letter : typed) {
    const bool is_kept = (letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z') ||
                         (letter >= '0' && letter <= '9') || letter == '-';
    if (is_kept) {
      name += letter;
    } else if (letter == ' ' || letter == '_') {
      name += '-';
    }
  }
  const size_t first = name.find_first_not_of('-');
  if (first == std::string::npos) return {};
  name = name.substr(first, name.find_last_not_of('-') - first + 1);
  if (name.size() > kDeviceNameMaxLength) name = name.substr(0, name.find_last_not_of('-', kDeviceNameMaxLength - 1) + 1);
  return name;
}

}  // namespace network
