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
                                   const RestAlarmCall& call) {
  if (settings.ha_rest_alarm == HaRestAlarm::off || rest_key == last_rest_key_) return;
  last_rest_key_ = std::string(rest_key);  // seen: sent now or never
  if (late_ms > kRestAlarmLateMs) return;
  send(settings, call, {}, false, {});
}

void RestAlarmSender::send_test(const HaSettings& settings, const RestAlarmCall& call, Done on_done,
                                std::function<void(bool)> on_ring_over) {
  send(settings, call, std::move(on_done), true, std::move(on_ring_over));
}

void RestAlarmSender::send(const HaSettings& settings, const RestAlarmCall& call, Done on_done, bool is_test,
                           std::function<void(bool)> on_ring_over) {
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
  const std::string server_url = get_server_url ? get_server_url() : std::string();
  if (get_rest_alarm_missing(settings, !server_url.empty(), call.rest_alarm) != RestAlarmMissing::none ||
      settings.ha_rest_alarm == HaRestAlarm::off) {
    return finish(std::unexpected(shared::Error::not_found));
  }
  const bool is_speaker = settings.ha_rest_alarm == HaRestAlarm::speaker;
  std::string path;
  std::string body;
  std::string log_path;
  Players players;
  if (is_speaker) {
    // There: get_rest_alarm_missing said none.
    players = std::make_shared<const std::vector<std::string>>(get_alarm_speaker_ids(settings));
    path = std::string(kPlayMediaPath);
    body = encode_announce_body(
        *players, make_sound_url(server_url, get_speaker_sound(call.rest_alarm), get_ring_seconds(call.stop_s)));
  } else {
    const std::string service = get_notify_service(settings.notify_action);
    if (service.empty()) return finish(std::unexpected(shared::Error::input_invalid));
    path = std::string(kNotifyPath) + service;
    body = encode_notify_body(call.message);
    log_path = std::string(kNotifyLoggedPath);  // the service's name is the owner's phone
  }
  if (body.empty()) return finish(std::unexpected(shared::Error::storage_failed));
  const std::string_view kind = is_speaker ? "speaker" : "notify";
  // Every send moves the generation on: a stop for an older one (its timer, a late answer) never stops this one, and
  // a sound still ringing is over for whoever waits on it.
  end_ring(false);
  const uint32_t generation = ++stop_generation_;
  connection_.post_resource(
      std::move(path), std::move(body),
      [this, alive = std::weak_ptr<bool>(alive_), finish, is_open, kind, players, generation, is_test,
       on_ring_over = std::move(on_ring_over), stop_s = call.stop_s](shared::Result<std::vector<uint8_t>> reply) {
        if (alive.expired()) return;
        // Dropped at kRestAlarmAnswerMs, but HaConnection can't cancel a request: a sound Home Assistant started late
        // is stopped at once (a late alarm is useless), on each player still playing it.
        if (!*is_open) {
          // Only while no newer alarm or test went since: its sound is not this one's to stop.
          if (reply && players && generation == stop_generation_) {
            stop_sound(*players, "rest alarm: late, sound stopped");
          }
          return;
        }
        if (!reply) {
          write_log("rest alarm: " + std::string(kind) + " not sent (" + std::string(shared::to_error_name(reply.error())) +
                    ")");
          return finish(std::unexpected(reply.error()));
        }
        write_log("rest alarm: " + std::string(kind) + " sent");
        finish({});
        if (players) post_stop(players, stop_s, is_test, on_ring_over);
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

// Alarm stops after: counted from the sound's start (Home Assistant's answer). The file ends by itself then; this stops
// a player still on it (one that buffered late, or plays it again). A tap on the board while it rings stops it sooner,
// as every rest alarm; checked every kRingCheckMs, a touch within kTapGraceMs of the start not counted (the finger of
// SEND TEST, a set being logged as the rest ran out).
void RestAlarmSender::post_stop(Players players, int32_t stop_s, bool is_test, std::function<void(bool)> on_ring_over) {
  const uint32_t generation = ++stop_generation_;
  ring_ = Ring{.generation = generation, .players = players, .is_test = is_test, .on_over = std::move(on_ring_over)};
  // Alarm stops after is 5, 10 or 30 s (no Never since 2026-12-28); a value not above 0 is never given, and would
  // leave the file to its own end.
  const int64_t stop_ms = stop_s > 0 ? int64_t{stop_s} * 1000 : 0;
  const int64_t ring_ms = int64_t{get_ring_seconds(stop_s)} * 1000;
  if (stop_ms == 0 && !get_touch_idle_ms) return end_ring(false);  // nothing watches the ring
  check_ring(std::move(players), generation, kRingCheckMs, stop_ms, ring_ms);
}

void RestAlarmSender::check_ring(Players players, uint32_t generation, int64_t at_ms, int64_t stop_ms, int64_t ring_ms) {
  scheduler_.post_delayed_job(
      kRingCheckMs, [this, alive = std::weak_ptr<bool>(alive_), players, generation, at_ms, stop_ms, ring_ms] {
        if (alive.expired() || generation != stop_generation_) return;
        const bool is_tapped = get_touch_idle_ms && get_touch_idle_ms() + kTapGraceMs < at_ms;
        const bool is_over = stop_ms > 0 && at_ms >= stop_ms;
        if (is_tapped || is_over) {
          stop_sound(*players, is_tapped ? "rest alarm: sound stopped by a tap" : "rest alarm: sound stopped");
          return end_ring(is_tapped);
        }
        if (at_ms < ring_ms) return check_ring(players, generation, at_ms + kRingCheckMs, stop_ms, ring_ms);
        end_ring(false);
      });
}

shared::Result<void> RestAlarmSender::stop_test() {
  if (!is_test_ringing()) return {};
  const Players players = ring_->players;
  ++stop_generation_;  // the ring's checks do nothing more
  const HaStatus status = connection_.get_status();
  if (status != HaStatus::connected) {
    // The sound plays on to its file's end: never "Stopped." (code review 2026-12-29).
    write_log("rest alarm: test not stopped, not connected");
    ring_.reset();
    return std::unexpected(status == HaStatus::logged_out ? shared::Error::auth_rejected
                                                          : shared::Error::network_unreachable);
  }
  if (players) {
    std::string body = encode_entity_body(*players);
    if (!body.empty()) {
      write_log("rest alarm: test stopped");
      connection_.post_resource(std::string(kMediaStopPath), std::move(body),
                                [](shared::Result<std::vector<uint8_t>>) {});
    }
  }
  end_ring(true);
  return {};
}

void RestAlarmSender::end_ring(bool is_stopped) {
  if (!ring_) return;
  const std::function<void(bool)> on_over = std::move(ring_->on_over);
  ring_.reset();
  if (on_over) on_over(is_stopped);
}

void RestAlarmSender::stop_sound(const std::vector<std::string>& players, std::string_view line) {
  if (connection_.get_status() != HaStatus::connected) return;  // nothing waits for a connect
  std::vector<std::string> playing;
  for (const std::string& player : players) {
    const std::string content_id = get_speaker_content_id ? get_speaker_content_id(player) : std::string();
    if (is_announcement_id(content_id)) playing.push_back(player);  // else the music (or nothing): left alone
  }
  if (playing.empty()) return;
  std::string body = encode_entity_body(playing);
  if (body.empty()) return;
  write_log(line);
  connection_.post_resource(std::string(kMediaStopPath), std::move(body), [](shared::Result<std::vector<uint8_t>>) {});
}

}  // namespace home_assistant
