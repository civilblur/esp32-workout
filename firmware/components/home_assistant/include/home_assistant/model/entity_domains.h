// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_domains.h at a4cb6b61; changed: only the domains this firmware has a picker for; kNotifyDomain and kTtsDomains added; no playback pseudo-domain
#pragma once

// The domains each entity picker lists, defined once here so they aren't defined per page. A picker's segments come
// from these lists, in this order.

#include <array>
#include <string_view>

namespace home_assistant {

// Something to run.
inline constexpr std::array<std::string_view, 5> kActionDomains{"script", "scene", "automation", "button",
                                                                "input_button"};
// The media player picker.
inline constexpr std::array<std::string_view, 1> kMediaPlayerDomains{"media_player"};
// PRESENCE SENSOR: binary sensors (the picker narrows them by device class).
inline constexpr std::array<std::string_view, 1> kPresenceDomains{"binary_sensor"};
// RELATIVE BRIGHTNESS: lights and light groups (an old-style group.* has no brightness).
inline constexpr std::array<std::string_view, 1> kLightDomains{"light"};
// VOICE (the Speaker rest alarm): text-to-speech entities.
inline constexpr std::array<std::string_view, 1> kTtsDomains{"tts"};
// The notify services: not entities, so no picker domain list; the list comes from /api/services.
inline constexpr std::string_view kNotifyDomain = "notify";

}  // namespace home_assistant
