#pragma once
// The rest alarm on Home Assistant (GLOSSARY "Rest alarm on Home Assistant"; task 6c-6b, rulings R50, R53, R56): when
// the app's rest-end watch (app/service/rest_alarm_watch.h) sees a rest run out, one alarm with the message, by the
// `ha_settings` record's choice:
// - Notify: POST /api/services/notify/<name> {"message": …} (logged as
//   kNotifyLoggedPath).
// - Speaker: POST /api/services/media_player/play_media on every Alarm speaker at once (one call naming them all;
//   get_alarm_speakers: the Media player while none is chosen), media_content_id the rest alarm sound on
//   the workout server (<get_server_url>/api/v1/sounds/<sound>/<seconds>.wav, model/rest_alarm.h; the player fetches
//   it), media_content_type music, announce true (a player that can pauses its music and resumes it). The file rings
//   for Alarm stops after and ends by itself; after stop_s (Alarm stops after: 5, 10 or 30 s), or at a tap on the board while it rings
//   (get_touch_idle_ms), media_player.media_stop goes to those speakers too, each only if it still plays the sound
//   (get_speaker_content_id says so) and Home Assistant is still connected. Many players keep the music's
//   media_content_id during an announcement: then nothing is stopped, which is safe (the file ends by itself).
// - STOP TEST (GLOSSARY "Stop test", owner 2026-12-29): while a test's sound rings, stop_test sends media_stop to
//   every speaker it plays on, whatever they report (the owner asked for it), and the ring ends.
// Once per rest (its key), never for a rest that ran out longer than kRestAlarmLateMs ago (a screen opened late),
// nothing while Home Assistant is not connected or a target is missing, and nothing later: no queue, no retry. A
// send not answered within kRestAlarmAnswerMs is dropped (timed_out). HaConnection can't cancel the request, so Home
// Assistant may still run it later: a Speaker answer that comes after the drop sends media_stop at once (if the
// player still plays the sound), and a Notify one is a phone push that can't be taken back. Nothing here logs the notify action, an entity,
// the message, the server's address, a token or a network name. Main loop only; callbacks after it is freed do
// nothing.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/model/rest_alarm.h"
#include "home_assistant/port/ha_connection.h"
#include "shared/model/error.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

inline constexpr uint32_t kRestAlarmAnswerMs = 10'000;
inline constexpr uint32_t kRingCheckMs = 250;  // how often a ringing sound looks for a tap
inline constexpr int64_t kTapGraceMs = 500;    // a touch this soon after the sound's start does not stop it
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
  // (its set and its end), so a rest seen again sends nothing twice.
  void on_rest_over(std::string_view rest_key, int64_t late_ms, const HaSettings& settings, const RestAlarmCall& call);
  // SEND TEST: the alarm now with the choice given. on_done once: done, or why not: auth_rejected (logged out),
  // network_unreachable (not connected), not_found (off, or a target missing), timed_out, or Home Assistant's refusal.
  // Speaker, done: its sound rings, and on_ring_over comes once when the ring ends: true when stopped (a tap on the
  // board, stop_test), false when over (Alarm stops after, the file's end, a newer alarm or test); at once when nothing
  // watches the ring (no stop time and no tap check).
  void send_test(const HaSettings& settings, const RestAlarmCall& call, Done on_done,
                 std::function<void(bool is_stopped)> on_ring_over = {});
  // STOP TEST: a test's sound rings now (between send_test's on_done and its on_ring_over).
  bool is_test_ringing() const { return ring_ && ring_->is_test; }
  // STOP TEST: media_stop to every speaker the test's sound plays on, and the ring ends (on_ring_over). Not connected:
  // nothing can stop it, the ring is dropped without on_ring_over and the answer says why (auth_rejected logged out,
  // network_unreachable otherwise), as a failed SEND TEST (code review 2026-12-29). Nothing while no test's sound
  // rings.
  shared::Result<void> stop_test();

  // The workout server's base URL now (server_sync::to_base_url); empty: the board has no server address.
  std::function<std::string()> get_server_url;
  // The media_content_id now of the entity the sound was played on, while it is still the Alarm speaker
  // (home_assistant::HaMediaSource::get_speaker_content_id); empty: none known.
  std::function<std::string(std::string_view entity_id)> get_speaker_content_id;
  // How long since the last touch on the board (LVGL's inactive time); none: a tap never stops the sound.
  std::function<int64_t()> get_touch_idle_ms;
  std::function<void(std::string_view)> log;  // never the action, an entity, the message, the server, a token or a network

 private:
  using Players = std::shared_ptr<const std::vector<std::string>>;
  // The sound ringing now: on which speakers, and who hears its end.
  struct Ring {
    uint32_t generation = 0;
    Players players;
    bool is_test = false;
    std::function<void(bool is_stopped)> on_over;
  };

  void send(const HaSettings& settings, const RestAlarmCall& call, Done on_done, bool is_test,
            std::function<void(bool)> on_ring_over);
  void post_stop(Players players, int32_t stop_s, bool is_test, std::function<void(bool)> on_ring_over);
  void check_ring(Players players, uint32_t generation, int64_t at_ms, int64_t stop_ms, int64_t ring_ms);
  // media_stop to those of the players still playing the sound (get_speaker_content_id).
  void stop_sound(const std::vector<std::string>& players, std::string_view line);
  void end_ring(bool is_stopped);  // the ring is over: its on_over, once
  void write_log(std::string_view line) const;

  HaConnection& connection_;
  shared::Scheduler& scheduler_;
  std::string last_rest_key_;  // the rest whose end was last seen
  uint32_t stop_generation_ = 0;  // a stop posted for an older announcement does nothing
  std::optional<Ring> ring_;      // while a sound rings
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace home_assistant
