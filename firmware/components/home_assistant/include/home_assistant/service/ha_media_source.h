// Copied from esp32-music-display components/home_assistant/include/home_assistant/service/ha_media_source.h at 63816ace; changed: implements media::MediaSource (get_state, on_changed only on a real change, on_position on the Scheduler); set_entities and set_status in place of start/stop, the `player` NVS settings and set_link (a playback control entity and the Alarm speaker's media_content_id added; one volume entity for NERV's volume control and level entities); no volume-only scope, covers, player check or done callbacks
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/model/media_player_mapping.h"
#include "home_assistant/port/ha_connection.h"
#include "media/port/media_source.h"
#include "shared/port/clock.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

// The entities HaMediaSource watches (HaSettingsController): the media entities, and the Alarm speakers while the rest
// alarm is Speaker (none otherwise: nothing to stop).
struct MediaWatch {
  MediaEntityIds media;
  std::vector<std::string> speakers;

  bool operator==(const MediaWatch&) const = default;
};

// Home Assistant's media player as the media source (GLOSSARY "Media player", "Playback control", "Volume control",
// "Volume level"):
// watches each distinct entity of its MediaWatch once (the watcher "media"; an entity two roles share costs one
// watch), maps the media player's state (make_now_playing), the playback control's (its state for
// is_play_before_next, can_previous_track), the volume control's (make_volume_state: can_set) and the volume level's
// (the level shown), and sends play/pause, next and previous to the playback control, the volume to the volume
// control (whether the level follows is the level entity's affair; owner 2026-12-30). Available only with a player set, Home
// Assistant connected and a player state reported that is not unavailable; otherwise get_state() is MediaState{}. on_changed fires only when what MUSIC shows changed (all of
// MediaState but the position); on_position when only the position moved: each second while playing (the scheduler;
// only a value not told yet), and on a report that moves it. LOG OUT forgets the player's state. The position is
// extrapolated from the latest report (media_position + media_position_updated_at, a clock behind the report counting
// as 0 s), clamped to the duration when known. Next on an idle or off playback control sends play first and next
// once it plays (is_play_before_next). A failed call changes nothing. Main loop only; the connection and the scheduler must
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

  // The entities to follow. Moves the watches: an entity whose roles changed is watched again (its state comes
  // again), one no role names any more is no longer watched; a role whose entity changed counts from its first report.
  void set_entities(const MediaWatch& watch);
  const MediaWatch& get_entities() const { return watch_; }
  // Home Assistant's status changed (app::AppPorts::on_ha_status).
  void set_status(HaStatus status);
  // An Alarm speaker's media_content_id as last reported (the rest alarm's announcement check, RestAlarmSender);
  // empty unless entity_id is one of the Alarm speakers watched now (one changed during a ring is not the sound's),
  // and while it is not connected, not reported or unavailable.
  std::string get_speaker_content_id(std::string_view entity_id) const;

 private:
  bool is_available() const;
  bool is_playing() const { return is_available() && now_playing_.state == PlaybackState::playing; }
  int32_t get_position_s() const;
  void apply_entity_state(const EntityState& entity);
  // A role's state: none (its entity changed, or a LOG OUT). The player's forgets a waiting next too.
  void forget_player();
  void forget_control();
  void forget_volume();
  void forget_level();
  void forget_speaker();
  // After anything that may change the state: on_changed or on_position against `before`, and the ticks.
  void tell_change(const media::MediaState& before);
  void refresh_ticks();
  void post_tick();
  void send_call(const ServiceCall& call);
  void stop_watches();

  HaConnection& connection_;
  const shared::Clock& clock_;
  shared::Scheduler& scheduler_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  HaStatus status_;
  MediaWatch watch_;  // empty ids: none
  bool has_report_ = false;  // the player has reported a state since its entity was set
  NowPlaying now_playing_;   // its latest state
  // The playback control's latest state (unavailable until it reports) and its PREVIOUS_TRACK.
  PlaybackState control_state_ = PlaybackState::unavailable;
  bool can_previous_ = false;
  VolumeState volume_;  // the volume control's: whether a level can be set
  VolumeState level_;   // the volume level's: the level shown
  // Each Alarm speaker's latest report: its state and media_content_id attribute.
  struct SpeakerReport {
    std::string entity_id;
    bool has_report = false;
    PlaybackState state = PlaybackState::unavailable;
    std::string content_id;
  };
  std::vector<SpeakerReport> speakers_;
  bool is_ticking_ = false;
  int32_t told_position_s_ = 0;  // the position last told (on_changed or on_position): a tick repeats none
  uint32_t tick_generation_ = 0;  // a tick posted under an older one does nothing
  // Play sent for a next (is_play_before_next): next once it plays, until this uptime.
  std::optional<int64_t> next_after_play_until_ms_;
};

}  // namespace home_assistant
