// Copied from esp32-music-display components/home_assistant/include/home_assistant/service/ha_media_source.h at 63816ace; changed: implements media::MediaSource (get_state, on_changed only on a real change, on_position on the Scheduler); set_player and set_status in place of start/stop, get_media_content_id, the `player` NVS settings and set_link; no volume-only scope, volume entities, covers, player check or done callbacks
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/model/media_player_mapping.h"
#include "home_assistant/port/ha_connection.h"
#include "media/port/media_source.h"
#include "shared/port/clock.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

// Home Assistant's media player as the media source (GLOSSARY "Media player"): watches the chosen media player (the
// watcher "media"), maps its state (make_now_playing, make_volume_state, can_previous_track) and sends the
// media_player service calls. Available only with a player set, Home Assistant connected and a state reported that is
// not unavailable; otherwise get_state() is MediaState{}. on_changed fires only when what MUSIC shows changed (all of
// MediaState but the position); on_position when only the position moved: each second while playing (the scheduler;
// only a value not told yet), and on a report that moves it. LOG OUT forgets the player's state. The position is
// extrapolated from the latest report (media_position + media_position_updated_at, a clock behind the report counting
// as 0 s), clamped to the duration when known. Next on an idle or off media player sends play first and next once it
// plays (is_play_before_next). A failed call changes nothing. Main loop only; the connection and the scheduler must
// outlive it (a tick left after it is freed does nothing).
class HaMediaSource final : public media::MediaSource {
 public:
  // Reads connection.get_status() once; set_status carries it on (HaConnection::on_status_changed is not its own).
  HaMediaSource(HaConnection& connection, const shared::Clock& clock, shared::Scheduler& scheduler);
  ~HaMediaSource() override;
  HaMediaSource(const HaMediaSource&) = delete;
  HaMediaSource& operator=(const HaMediaSource&) = delete;

  media::MediaState get_state() const override;
  void play_pause() override;
  void next() override;
  void previous() override;
  void set_volume(int32_t pct) override;

  // The media player to follow (HaSettings::media_player); nullopt: none. Moves the watch; the new player's state
  // counts from its first report.
  void set_player(std::optional<EntityOption> player);
  // Home Assistant's status changed (app::AppPorts::on_ha_status).
  void set_status(HaStatus status);
  // The player's media_content_id as last reported (the rest alarm's announcement check, RestAlarmSender); empty
  // while it is not available.
  std::string get_media_content_id() const { return is_available() ? media_content_id_ : std::string(); }

 private:
  bool is_available() const;
  bool is_playing() const { return is_available() && now_playing_.state == PlaybackState::playing; }
  int32_t get_position_s() const;
  void apply_entity_state(const EntityState& entity);
  void forget_report();  // the player's state and a waiting next: none (a new player, a LOG OUT)
  // After anything that may change the state: on_changed or on_position against `before`, and the ticks.
  void tell_change(const media::MediaState& before);
  void refresh_ticks();
  void post_tick();
  void send_call(const ServiceCall& call);
  void stop_watch();

  HaConnection& connection_;
  const shared::Clock& clock_;
  shared::Scheduler& scheduler_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  HaStatus status_;
  std::string player_id_;    // the media player's entity id; empty: none
  bool has_report_ = false;  // the player has reported a state since set_player
  NowPlaying now_playing_;   // its latest state
  std::string media_content_id_;  // its latest media_content_id attribute
  VolumeState volume_;
  bool can_previous_ = false;
  bool is_ticking_ = false;
  int32_t told_position_s_ = 0;  // the position last told (on_changed or on_position): a tick repeats none
  uint32_t tick_generation_ = 0;  // a tick posted under an older one does nothing
  // Play sent for a next (is_play_before_next): next once it plays, until this uptime.
  std::optional<int64_t> next_after_play_until_ms_;
};

}  // namespace home_assistant
