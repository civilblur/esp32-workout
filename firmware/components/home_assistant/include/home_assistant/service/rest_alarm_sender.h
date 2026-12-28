#pragma once
// The rest alarm on Home Assistant (GLOSSARY "Rest alarm on Home Assistant"; task 6c-6b, rulings R50, R53, R56): when
// the app's rest-end watch (app/service/rest_alarm_watch.h) sees a rest run out, one alarm with the message, by the
// `ha_settings` record's choice:
// - Notify: POST /api/services/notify/<name> {"message": …} (as reminder::HaNotifier; logged as
//   kNotifyLoggedPath).
// - Speaker: POST /api/services/media_player/play_media on the Music player, media_content_id
//   media-source://tts/<voice>?message=…, announce true (a player that can pauses its music and resumes it). After
//   stop_s (Alarm stops after; 0: never) media_player.media_stop goes only if the player still plays the announcement
//   (get_player_content_id says so) and Home Assistant is still connected; else nothing.
// Once per rest (its key), never for a rest that ran out longer than kRestAlarmLateMs ago (a screen opened late),
// nothing while Home Assistant is not connected or a target is missing, and nothing later: no queue, no retry. A
// send not answered within kRestAlarmAnswerMs is dropped (timed_out). Nothing here logs the notify action, an entity,
// the message, a token or a network name. Main loop only; callbacks after it is freed do nothing.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/port/ha_connection.h"
#include "shared/model/error.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

inline constexpr uint32_t kRestAlarmAnswerMs = 10'000;
inline constexpr int64_t kRestAlarmLateMs = 10'000;
inline constexpr std::string_view kPlayMediaPath = "/api/services/media_player/play_media";
inline constexpr std::string_view kMediaStopPath = "/api/services/media_player/media_stop";

class RestAlarmSender {
 public:
  using Done = std::function<void(shared::Result<void>)>;

  RestAlarmSender(HaConnection& connection, shared::Scheduler& scheduler);
  ~RestAlarmSender();
  RestAlarmSender(const RestAlarmSender&) = delete;
  RestAlarmSender& operator=(const RestAlarmSender&) = delete;

  // A rest ran out late_ms ago (the app's rest-end watch, app/service/rest_alarm_watch.h); rest_key names that rest
  // (its set and its end), so a rest seen again sends nothing twice. stop_s: Alarm stops after
  // (settings.rest_alarm_stop_s).
  void on_rest_over(std::string_view rest_key, int64_t late_ms, const HaSettings& settings, std::string_view message,
                    int32_t stop_s);
  // SEND TEST: the alarm now with the choice given. on_done once: done, or why not: auth_rejected (logged out),
  // network_unreachable (not connected), not_found (off, or a target missing), timed_out, or Home Assistant's refusal.
  void send_test(const HaSettings& settings, std::string_view message, int32_t stop_s, Done on_done);

  // The Music player's media_content_id now (home_assistant::HaMediaSource); empty: none known.
  std::function<std::string()> get_player_content_id;
  std::function<void(std::string_view)> log;  // never the action, an entity, the message, a token or a network name

 private:
  void send(const HaSettings& settings, std::string_view message, int32_t stop_s, Done on_done);
  void post_stop(std::string player_id, int32_t stop_s);
  void write_log(std::string_view line) const;

  HaConnection& connection_;
  shared::Scheduler& scheduler_;
  std::string last_rest_key_;  // the rest whose end was last seen
  uint32_t stop_generation_ = 0;  // a stop posted for an older announcement does nothing
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace home_assistant
