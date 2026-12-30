// Copied from esp32-music-display components/home_assistant/src/service/ha_media_source.cpp at 63816ace, the position from components/player/src/model/now_playing.cpp (get_position_s, get_play_times); changed: media::MediaSource's get_state, on_changed only on a real change and on_position ticked on the Scheduler; set_entities and set_status in place of start/stop, the NVS settings and set_link (the playback control and the Alarm speaker added; one volume entity); no covers, player check, logs or done callbacks
#include "home_assistant/service/ha_media_source.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace home_assistant {
namespace {

constexpr std::string_view kWatcher = "media";
constexpr uint32_t kTickMs = 1000;
constexpr double kMaxSeconds = std::numeric_limits<int32_t>::max();

bool has_duration(const NowPlaying& now_playing) {
  return std::isfinite(now_playing.duration_s) && now_playing.duration_s > 0.0;
}

// The reported position, moved on by the time since the report while playing; not clamped.
double get_reported_position_s(const NowPlaying& now_playing, int64_t now_unix_s) {
  double position_s = std::isfinite(now_playing.position_s) ? now_playing.position_s : 0.0;
  if (now_playing.state == PlaybackState::playing && now_playing.position_updated_at_s > 0) {
    position_s += static_cast<double>(std::max<int64_t>(0, now_unix_s - now_playing.position_updated_at_s));
  }
  return position_s;
}

// The roles an entity has in a MediaWatch, as bits.
constexpr uint8_t kPlayerRole = 1;
constexpr uint8_t kControlRole = 2;
constexpr uint8_t kVolumeRole = 4;
constexpr uint8_t kSpeakerRole = 8;
constexpr uint8_t kLevelRole = 16;

// Each distinct entity of `watch` once, with its roles.
std::vector<std::pair<std::string, uint8_t>> get_watched(const MediaWatch& watch) {
  std::vector<std::pair<std::string, uint8_t>> watched;
  const auto add = [&watched](const std::string& id, uint8_t role) {
    if (id.empty()) return;
    for (auto& [entity_id, roles] : watched) {
      if (entity_id == id) {
        roles |= role;
        return;
      }
    }
    watched.emplace_back(id, role);
  };
  add(watch.media.player, kPlayerRole);
  add(watch.media.control, kControlRole);
  add(watch.media.volume, kVolumeRole);
  add(watch.media.level, kLevelRole);
  for (const std::string& speaker : watch.speakers) add(speaker, kSpeakerRole);
  return watched;
}

uint8_t get_roles(const std::vector<std::pair<std::string, uint8_t>>& watched, std::string_view id) {
  for (const auto& [entity_id, roles] : watched) {
    if (entity_id == id) return roles;
  }
  return 0;
}

// What MUSIC redraws for: all of the state but the position.
media::MediaState without_position(media::MediaState state) {
  state.position_s = 0;
  return state;
}

}  // namespace

HaMediaSource::HaMediaSource(HaConnection& connection, const shared::Clock& clock, shared::Scheduler& scheduler)
    : connection_(connection), clock_(clock), scheduler_(scheduler), status_(connection.get_status()) {}

HaMediaSource::~HaMediaSource() { stop_watches(); }

media::MediaState HaMediaSource::get_state() const {
  if (!is_available()) return {};
  int32_t duration_s = 0;
  if (has_duration(now_playing_)) {
    duration_s = static_cast<int32_t>(std::lround(std::min(now_playing_.duration_s, kMaxSeconds)));
  }
  return {.is_available = true,
          .title = now_playing_.title,
          .artist = now_playing_.artist,
          .is_playing = now_playing_.state == PlaybackState::playing,
          .position_s = get_position_s(),
          .duration_s = duration_s,
          // The Volume level's report; until it has one, the Volume control's (never 0 % while unknown, code
          // review 2026-12-30).
          .volume_pct = level_.level_pct.value_or(volume_.level_pct.value_or(0)),
          .can_previous = can_previous_,
          .can_set_volume = volume_.can_set};
}

// The controls come with the media player (MediaEntityIds: no player, no control or volume either).
void HaMediaSource::play_pause() {
  const std::string& control = watch_.media.control;
  if (watch_.media.player.empty() || control.empty()) return;
  next_after_play_until_ms_.reset();
  send_call(make_playback_call(control, PlaybackCommand::play_pause));
}

void HaMediaSource::next() {
  const std::string& control = watch_.media.control;
  if (watch_.media.player.empty() || control.empty()) return;
  next_after_play_until_ms_.reset();
  if (is_play_before_next(control_state_)) {
    next_after_play_until_ms_ = clock_.get_uptime_ms() + kNextAfterPlayMs;  // before the call: it may fail at once
    send_call(make_play_call(control));
    return;
  }
  send_call(make_playback_call(control, PlaybackCommand::next_track));
}

void HaMediaSource::previous() {
  const std::string& control = watch_.media.control;
  if (watch_.media.player.empty() || control.empty()) return;
  next_after_play_until_ms_.reset();
  send_call(make_playback_call(control, PlaybackCommand::previous_track));
}

// The slide's level goes to the Volume control; the shown level stays the Volume level's report (NERV OS's control vs
// level; owner 2026-12-30: "whether that affects the level or not is not of you concern").
void HaMediaSource::set_volume(int32_t pct) {
  const std::string& volume = watch_.media.volume;
  if (watch_.media.player.empty() || volume.empty()) return;
  const auto level_pct = static_cast<uint8_t>(std::clamp<int32_t>(pct, 0, 100));
  connection_.send_service_call(make_volume_set_call(volume, level_pct), [](shared::Result<void>) {});
}

void HaMediaSource::set_entities(const MediaWatch& watch) {
  if (watch == watch_) return;
  const media::MediaState before = get_state();
  const auto old_watched = get_watched(watch_);
  const auto new_watched = get_watched(watch);
  for (const auto& [entity_id, roles] : old_watched) {
    if (get_roles(new_watched, entity_id) == 0) connection_.stop_entity_watch(entity_id, kWatcher);
  }
  if (watch.media.player != watch_.media.player) forget_player();
  if (watch.media.control != watch_.media.control) forget_control();
  if (watch.media.volume != watch_.media.volume) forget_volume();
  if (watch.media.level != watch_.media.level) forget_level();
  if (watch.speakers != watch_.speakers) {
    // A speaker still watched keeps its report (its watch goes on, no state comes again); a new one counts from its
    // first report.
    std::vector<SpeakerReport> kept;
    for (const std::string& speaker : watch.speakers) {
      const auto held = std::ranges::find(speakers_, speaker, &SpeakerReport::entity_id);
      kept.push_back(held != speakers_.end() ? std::move(*held) : SpeakerReport{.entity_id = speaker});
    }
    speakers_ = std::move(kept);
  }
  watch_ = watch;
  // Watched again when its roles changed: a role new to an entity gets that entity's state at once.
  for (const auto& [entity_id, roles] : new_watched) {
    if (get_roles(old_watched, entity_id) == roles) continue;
    connection_.start_entity_watch(
        entity_id, [this](const EntityState& entity) { apply_entity_state(entity); }, kWatcher);
  }
  tell_change(before);
}

std::string HaMediaSource::get_speaker_content_id(std::string_view entity_id) const {
  if (entity_id.empty() || status_ != HaStatus::connected) return {};
  for (const SpeakerReport& speaker : speakers_) {
    if (speaker.entity_id != entity_id) continue;
    const bool is_known = speaker.has_report && speaker.state != PlaybackState::unavailable;
    return is_known ? speaker.content_id : std::string();
  }
  return {};
}

void HaMediaSource::set_status(HaStatus status) {
  if (status == status_) return;
  const media::MediaState before = get_state();
  status_ = status;
  // A new login may reach another Home Assistant: the old state counts no more (a state kept through unreachable
  // does, as an unchanged one is not sent again).
  if (status_ == HaStatus::logged_out) {
    forget_player();
    forget_control();
    forget_volume();
    forget_level();
    forget_speaker();
  }
  tell_change(before);
}

void HaMediaSource::forget_player() {
  has_report_ = false;
  now_playing_ = {};
  next_after_play_until_ms_.reset();
}

void HaMediaSource::forget_control() {
  control_state_ = PlaybackState::unavailable;
  can_previous_ = false;
  next_after_play_until_ms_.reset();
}

void HaMediaSource::forget_volume() { volume_ = {}; }

void HaMediaSource::forget_level() { level_ = {}; }

void HaMediaSource::forget_speaker() {
  for (SpeakerReport& speaker : speakers_) {
    speaker.has_report = false;
    speaker.state = PlaybackState::unavailable;
    speaker.content_id.clear();
  }
}

bool HaMediaSource::is_available() const {
  return !watch_.media.player.empty() && status_ == HaStatus::connected && has_report_ &&
         now_playing_.state != PlaybackState::unavailable;
}

int32_t HaMediaSource::get_position_s() const {
  double position_s = std::max(0.0, get_reported_position_s(now_playing_, clock_.get_unix_s()));
  if (has_duration(now_playing_)) position_s = std::min(position_s, now_playing_.duration_s);
  return static_cast<int32_t>(std::min(position_s, kMaxSeconds));  // whole seconds, rounded down
}

// One report, for every role its entity has.
void HaMediaSource::apply_entity_state(const EntityState& entity) {
  const std::string_view id{entity.entity_id};
  if (id.empty()) return;
  const media::MediaState before = get_state();
  const NowPlaying reported = make_now_playing(entity);
  if (id == watch_.media.player) {
    has_report_ = true;
    now_playing_ = reported;
  }
  if (id == watch_.media.volume) volume_ = make_volume_state(entity);
  if (id == watch_.media.level) level_ = make_volume_state(entity);
  for (SpeakerReport& speaker : speakers_) {
    if (speaker.entity_id != id) continue;
    speaker.has_report = true;
    speaker.state = reported.state;
    speaker.content_id = std::string(get_entity_attribute(entity, "media_content_id"));
  }
  if (id == watch_.media.control) {
    control_state_ = reported.state;
    can_previous_ = can_previous_track(entity);
    if (next_after_play_until_ms_ && control_state_ == PlaybackState::playing) {
      const bool is_in_time = clock_.get_uptime_ms() < *next_after_play_until_ms_;  // woken: now the next
      next_after_play_until_ms_.reset();
      if (is_in_time) send_call(make_playback_call(watch_.media.control, PlaybackCommand::next_track));
    }
  }
  tell_change(before);
}

void HaMediaSource::tell_change(const media::MediaState& before) {
  const media::MediaState after = get_state();
  refresh_ticks();
  told_position_s_ = after.position_s;  // a redraw shows it too
  if (without_position(before) != without_position(after)) {
    const std::function<void()> changed = on_changed;  // the holder may change in the call
    if (changed) changed();
  } else if (before.position_s != after.position_s) {
    const std::function<void(int32_t)> moved = on_position;
    if (moved) moved(after.position_s);
  }
}

void HaMediaSource::refresh_ticks() {
  const bool should_tick = is_playing();
  if (should_tick == is_ticking_) return;
  is_ticking_ = should_tick;
  ++tick_generation_;
  if (is_ticking_) post_tick();
}

void HaMediaSource::post_tick() {
  scheduler_.post_delayed_job(kTickMs, [this, alive = std::weak_ptr<bool>(alive_), generation = tick_generation_] {
    if (alive.expired() || generation != tick_generation_) return;
    post_tick();  // first: what hears the tick may free this
    const int32_t position_s = get_position_s();
    if (position_s == told_position_s_) return;  // e.g. held at the duration while still playing
    told_position_s_ = position_s;
    const std::function<void(int32_t)> moved = on_position;
    if (moved) moved(position_s);
  });
}

// A failed playback call changes nothing shown; a next waiting for its play is given up.
void HaMediaSource::send_call(const ServiceCall& call) {
  connection_.send_service_call(call, [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
    if (!result && !alive.expired()) next_after_play_until_ms_.reset();
  });
}

void HaMediaSource::stop_watches() {
  for (const auto& [entity_id, roles] : get_watched(watch_)) connection_.stop_entity_watch(entity_id, kWatcher);
}

}  // namespace home_assistant
