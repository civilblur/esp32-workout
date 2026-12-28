// Copied from esp32-music-display components/trigger/include/trigger/model/trigger_call.h at 63816ace; changed: nothing
#pragma once

#include <string_view>

#include "home_assistant/model/ws_protocol.h"
#include "shared/model/error.h"

namespace trigger {

// Whether a picker row shows the entity's state: only automations have one worth reading (On / Off: enabled). A
// script's Off only means "not running now" and reads as disabled (UX 6c-5b finding 10); scenes and buttons hold the
// time they last ran.
bool is_trigger_state_shown(std::string_view entity_id);

// script/scene → turn_on, automation → trigger, button/input_button → press; unsupported for other domains.
shared::Result<home_assistant::ServiceCall> make_trigger_call(std::string_view entity_id);

}  // namespace trigger
