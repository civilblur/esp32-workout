#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace network {

// What the device calls itself on Wi-Fi (its DHCP hostname). Default SIBYL-{id}: id is 4 hex digits from the
// chip's factory MAC address (its last two bytes; read, never written), so each board differs.
inline constexpr std::string_view kDeviceNamePrefix = "SIBYL-";
inline constexpr size_t kDeviceNameMaxLength = 32;  // a hostname label is at most 63; DHCP servers often show 32

std::string make_default_device_name(std::string_view device_id);  // "SIBYL-7F3A"
// A name as a hostname allows: letters, digits and hyphens (spaces and underscores become hyphens, anything else
// dropped), no hyphen at either end, at most kDeviceNameMaxLength; empty when nothing is left (then the default).
std::string make_device_name(std::string_view typed);

}  // namespace network
