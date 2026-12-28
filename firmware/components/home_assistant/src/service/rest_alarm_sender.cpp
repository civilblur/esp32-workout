// RestAlarmSender: see home_assistant/service/rest_alarm_sender.h.
#include "home_assistant/service/rest_alarm_sender.h"

#include <optional>
#include <utility>
#include <vector>

#include "home_assistant/model/http_log.h"
#include "home_assistant/model/notify_call.h"
#include "home_assistant/model/rest_alarm.h"

namespace home_assistant {

RestAlarmSender::RestAlarmSender(HaConnection& connection, shared::Scheduler& scheduler)
    : connection_(connection), scheduler_(scheduler) {}

RestAlarmSender::~RestAlarmSender() { *alive_ = false; }

void RestAlarmSender::write_log(std::string_view line) const {
  if (log) log(line);
}

void RestAlarmSender::on_rest_over(std::string_view rest_key, int64_t late_ms, const HaSettings& settings,
                                   std::string_view message, int32_t stop_s) {
  if (settings.ha_rest_alarm == HaRestAlarm::off || rest_key == last_rest_key_) return;
  last_rest_key_ = std::string(rest_key);  // seen: sent now or never
  if (late_ms > kRestAlarmLateMs) return;
  send(settings, message, stop_s, {});
}

void RestAlarmSender::send_test(const HaSettings& settings, std::string_view message, int32_t stop_s,
                                Done on_done) {
  send(settings, message, stop_s, std::move(on_done));
}

void RestAlarmSender::send(const HaSettings& settings, std::string_view message, int32_t stop_s, Done on_done) {
  // on_done once: the first of the answer and the time limit takes it; a late answer is dropped.
  auto waiting = std::make_shared<Done>(std::move(on_done));
  auto is_open = std::make_shared<bool>(true);
  const auto finish = [waiting, is_open](shared::Result<void> result) {
    *is_open = false;
    if (auto done = std::exchange(*waiting, nullptr)) done(result);
  };
  const HaStatus status = connection_.get_status();
  if (status != HaStatus::connected) {
    return finish(std::unexpected(status == HaStatus::logged_out ? shared::Error::auth_rejected
                                                                 : shared::Error::network_unreachable));
  }
  if (get_rest_alarm_missing(settings) != RestAlarmMissing::none || settings.ha_rest_alarm == HaRestAlarm::off) {
    return finish(std::unexpected(shared::Error::not_found));
  }
  const bool is_speaker = settings.ha_rest_alarm == HaRestAlarm::speaker;
  std::string path;
  std::string body;
  std::string log_path;
  std::string player_id;
  if (is_speaker) {
    player_id = settings.media_player->entity_id;
    path = std::string(kPlayMediaPath);
    body = encode_announce_body(player_id, encode_tts_media_id(settings.ha_rest_alarm_voice->entity_id, message));
  } else {
    const std::string service = get_notify_service(settings.notify_action);
    if (service.empty()) return finish(std::unexpected(shared::Error::input_invalid));
    path = std::string(kNotifyPath) + service;
    body = encode_notify_body(message);
    log_path = std::string(kNotifyLoggedPath);  // the service's name is the owner's phone
  }
  if (body.empty()) return finish(std::unexpected(shared::Error::storage_failed));
  const std::string_view kind = is_speaker ? "speaker" : "notify";
  connection_.post_resource(
      std::move(path), std::move(body),
      [this, alive = std::weak_ptr<bool>(alive_), finish, is_open, kind, player_id,
       stop_s](shared::Result<std::vector<uint8_t>> reply) {
        if (alive.expired() || !*is_open) return;
        if (!reply) {
          write_log("rest alarm: " + std::string(kind) + " not sent (" + std::string(shared::to_error_name(reply.error())) +
                    ")");
          return finish(std::unexpected(reply.error()));
        }
        write_log("rest alarm: " + std::string(kind) + " sent");
        if (!player_id.empty()) post_stop(player_id, stop_s);
        finish({});
      },
      std::move(log_path));
  if (*is_open) {
    scheduler_.post_delayed_job(kRestAlarmAnswerMs, [this, alive = std::weak_ptr<bool>(alive_), finish, is_open] {
      if (alive.expired() || !*is_open) return;
      write_log("rest alarm: dropped, no answer in 10 s");
      finish(std::unexpected(shared::Error::timed_out));
    });
  }
}

// Alarm stops after: counted from the announcement's start (Home Assistant's answer).
void RestAlarmSender::post_stop(std::string player_id, int32_t stop_s) {
  const uint32_t generation = ++stop_generation_;
  if (stop_s <= 0) return;  // never given (Alarm stops after is 5, 10 or 30 s); the message's own end then
  scheduler_.post_delayed_job(
      static_cast<uint32_t>(stop_s) * 1000U,
      [this, alive = std::weak_ptr<bool>(alive_), generation, player_id = std::move(player_id)] {
        if (alive.expired() || generation != stop_generation_) return;
        if (connection_.get_status() != HaStatus::connected) return;  // nothing waits for a connect
        const std::string content_id = get_player_content_id ? get_player_content_id() : std::string();
        if (!is_announcement_id(content_id)) return;  // over: the music (or nothing) plays, and is left alone
        std::string body = encode_entity_body(player_id);
        if (body.empty()) return;
        write_log("rest alarm: announcement stopped");
        connection_.post_resource(std::string(kMediaStopPath), std::move(body),
                                  [](shared::Result<std::vector<uint8_t>>) {});
      });
}

}  // namespace home_assistant
