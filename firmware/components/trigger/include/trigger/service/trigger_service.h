// Copied from esp32-music-display components/trigger/include/trigger/service/trigger_service.h at 63816ace; changed: rewritten, only send_trigger's shape kept: the buttons are records handed in (no NVS entity, label, icon or last_triggered watch), run fails offline and after 10 s, auto workout music once per session
#pragma once

#include <cstdint>
#include <functional>

#include "history/model/training_state.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/port/ha_connection.h"
#include "journal/model/record.h"
#include "shared/model/error.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "trigger/model/trigger_record.h"

namespace trigger {

// Home Assistant's answer to a trigger call is waited for this long.
inline constexpr uint32_t kTriggerAnswerMs = 10'000;

// Runs trigger buttons (GLOSSARY "Trigger button") on Home Assistant. Runs on the main loop only.
class TriggerService {
 public:
  // `store`: namespace `trigger`, key `auto_session` (the session auto workout music last ran for).
  TriggerService(home_assistant::HaConnection& connection, shared::KvStore& store, shared::Scheduler& scheduler);

  // on_done gets, once: ok when Home Assistant ran it; network_unreachable when it is not connected (nothing sent) or
  // the socket dropped; timed_out when connected but no answer came within kTriggerAnswerMs; remote_rejected when it
  // answered with an error; unsupported for an entity that is no action. Nothing is shown as done before the answer.
  void run(const TriggerButton& button, std::function<void(shared::Result<void>)> on_done);

  // GLOSSARY "Auto workout music", for a new session's first set: runs the workout music button when the settings ask
  // for it, once per session id, also across a restart. on_sent gets the button as it is run, on_done its answer as
  // run's (R44: the session's media bar shows it as a tap). Home Assistant not connected: failed at once
  // (network_unreachable), not run later.
  void run_auto_workout_music(const journal::RecordId& session_id, const home_assistant::HaSettings& settings,
                              const history::TrainingState& state,
                              std::function<void(const TriggerButton&)> on_sent = {},
                              std::function<void(const TriggerButton&, shared::Result<void>)> on_done = {});

 private:
  home_assistant::HaConnection& connection_;
  shared::KvStore& store_;
  shared::Scheduler& scheduler_;
};

}  // namespace trigger
