// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_label.h at a4cb6b61; changed: comment without the reference repo's UI spec
#pragma once

// Custom labels: text the user types to show in place of an entity's name. Empty
// = the default, which follows the entity's name; a custom label stays when the entity changes.

#include <string>
#include <string_view>

namespace home_assistant {

// The typed text without its outer spaces, as stored; empty = back to the default.
std::string make_custom_label(std::string_view typed_text);

// The label shown: the custom label when set, else default_label (the entity's name, or e.g. "VOLUME").
std::string to_shown_label(std::string_view custom_label, std::string_view default_label);

}  // namespace home_assistant
