// Copied from esp32-music-display components/trigger/src/service/trigger_service.cpp at 63816ace; changed: rewritten, only send_trigger's shape kept (see the header)
#include "trigger/service/trigger_service.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "trigger/model/trigger_call.h"

namespace trigger {
namespace {

constexpr std::string_view kAutoSessionKey = "auto_session";

}  // namespace

TriggerService::TriggerService(home_assistant::HaConnection& connection, shared::KvStore& store,
                               shared::Scheduler& scheduler)
    : connection_(connection), store_(store), scheduler_(scheduler) {}

void TriggerService::run(const TriggerButton& button, std::function<void(shared::Result<void>)> on_done) {
  // on_done once: the first of the answer and the time limit takes it.
  auto waiting = std::make_shared<std::function<void(shared::Result<void>)>>(std::move(on_done));
  const auto finish = [waiting](shared::Result<void> result) {
    if (auto done = std::exchange(*waiting, nullptr)) done(result);
  };
  const shared::Result<home_assistant::ServiceCall> call = make_trigger_call(button.entity_id);
  if (!call) return finish(std::unexpected(call.error()));
  if (connection_.get_status() != home_assistant::HaStatus::connected) {
    return finish(std::unexpected(shared::Error::network_unreachable));
  }
  connection_.send_service_call(*call, finish);
  if (*waiting) {
    scheduler_.post_delayed_job(kTriggerAnswerMs,
                                [finish] { finish(std::unexpected(shared::Error::timed_out)); });
  }
}

void TriggerService::run_auto_workout_music(const journal::RecordId& session_id,
                                            const home_assistant::HaSettings& settings,
                                            const history::TrainingState& state,
                                            std::function<void(const TriggerButton&)> on_sent,
                                            std::function<void(const TriggerButton&, shared::Result<void>)> on_done) {
  if (!settings.auto_workout_music) return;
  const std::optional<TriggerButton> music = find_workout_music(state);
  if (!music) return;
  const std::string id = session_id.to_hex();
  if (store_.read_string(kAutoSessionKey) == id) return;
  // Stored before the call, so a restart mid-session never runs it twice; not stored, not run.
  if (!store_.write_string(kAutoSessionKey, id)) return;
  if (on_sent) on_sent(*music);
  run(*music, [music = *music, on_done = std::move(on_done)](shared::Result<void> result) {
    if (on_done) on_done(music, result);
  });
}

}  // namespace trigger
