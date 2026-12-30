// Copied from esp32-music-display tests/host/home_assistant/ha_media_source_test.cpp at 63816ace (from "watches the stored media player") and tests/host/player/now_playing_test.cpp (the position cases); changed: media::MediaSource's get_state, on_changed and on_position over set_entities and set_status; no NVS settings, covers, links or done callbacks; the playback control, volume control and Alarm speaker cases added
#include "home_assistant/service/ha_media_source.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "home_assistant/model/media_player_mapping.h"

using home_assistant::EntityOption;
using home_assistant::EntityState;
using home_assistant::HaStatus;
using home_assistant::MediaWatch;

namespace {

constexpr int64_t kTenOClockS = 1794564000;  // 2026-11-13T10:00:00Z
constexpr const char* kTenOClock = "2026-11-13T10:00:00+00:00";
constexpr const char* kPlayer = "media_player.k";

// "Midnight City" by M83, playing at 134 of 243 s (reported at ten o'clock), volume 0.45; VOLUME_SET and
// PREVIOUS_TRACK supported.
EntityState make_song(const char* state = "playing", const char* position = "134",
                      const char* updated_at = kTenOClock, const char* features = "20") {
  return {kPlayer,
          state,
          {{"media_title", "Midnight City"},
           {"media_artist", "M83"},
           {"media_position", position},
           {"media_duration", "243"},
           {"media_position_updated_at", updated_at},
           {"volume_level", "0.45"},
           {"supported_features", features}}};
}

// `player` for all three media entities (an older record, or Same as media player), no Alarm speaker.
MediaWatch make_watch(const std::string& player, const std::string& control = {}, const std::string& volume = {},
                      const std::string& speaker = {}, const std::string& level = {}) {
  const std::string volume_id = volume.empty() ? player : volume;
  return {.media = {.player = player,
                    .control = control.empty() ? player : control,
                    .volume = volume_id,
                    .level = level.empty() ? volume_id : level},
          .speakers = speaker.empty() ? std::vector<std::string>{} : std::vector<std::string>{speaker}};
}

// The Home Assistant media source over a fake connection (connected), its player media_player.k, the clock at ten
// o'clock; counts on_changed and records on_position.
struct SourceFixture {
  FakeHaConnection connection;
  FakeClock clock;
  FakeScheduler scheduler;
  std::optional<home_assistant::HaMediaSource> source;
  int changes = 0;
  std::vector<int32_t> positions;

  explicit SourceFixture(HaStatus status = HaStatus::connected, bool has_player = true) {
    connection.status = status;
    clock.unix_s = kTenOClockS;
    source.emplace(connection, clock, scheduler);
    source->on_changed = [this] { ++changes; };
    source->on_position = [this](int32_t position_s) { positions.push_back(position_s); };
    if (has_player) source->set_entities(make_watch(kPlayer));
  }

  void emit(const EntityState& entity) { connection.emit(entity); }
  // One second on the clock and the scheduler.
  void advance_s(int64_t seconds) {
    for (int64_t second = 0; second < seconds; ++second) {
      clock.advance_s(1);
      scheduler.advance_ms(1000);
    }
  }
};

}  // namespace

TEST_CASE("ha_media: maps the media player's state") {
  SourceFixture f;
  const int changes_before = f.changes;
  f.emit(make_song());
  const media::MediaState state = f.source->get_state();
  CHECK(state.is_available);
  CHECK(state.title == "Midnight City");
  CHECK(state.artist == "M83");
  CHECK(state.is_playing);
  CHECK(state.position_s == 134);
  CHECK(state.duration_s == 243);
  CHECK(state.volume_pct == 45);
  CHECK(state.can_previous);
  CHECK(state.can_set_volume);
  CHECK(f.changes == changes_before + 1);
}

TEST_CASE("ha_media: no player or not connected is not available") {
  SUBCASE("no player") {
    SourceFixture f{HaStatus::connected, false};
    CHECK_FALSE(f.source->get_state().is_available);
    CHECK(f.connection.watches.empty());
  }
  SUBCASE("connecting at the start") {
    SourceFixture f{HaStatus::connecting};
    f.emit(make_song());
    CHECK_FALSE(f.source->get_state().is_available);
  }
  SUBCASE("no state reported yet") {
    SourceFixture f;
    CHECK_FALSE(f.source->get_state().is_available);
  }
  SUBCASE("the entity unavailable") {
    SourceFixture f;
    f.emit({kPlayer, "unavailable", {}});
    CHECK_FALSE(f.source->get_state().is_available);
  }
}

TEST_CASE("ha_media: status unreachable makes it unavailable, connected again brings it back") {
  SourceFixture f;
  f.emit(make_song());
  const int changes_before = f.changes;
  f.source->set_status(HaStatus::unreachable);
  CHECK_FALSE(f.source->get_state().is_available);
  CHECK(f.changes == changes_before + 1);
  f.source->set_status(HaStatus::connecting);
  CHECK(f.changes == changes_before + 1);  // still not available: nothing shown changed
  f.source->set_status(HaStatus::connected);  // an unchanged state is not sent again: the last one counts
  CHECK(f.source->get_state().title == "Midnight City");
  CHECK(f.changes == changes_before + 2);
}

TEST_CASE("ha_media: logged out forgets the player's state and a waiting next") {
  SourceFixture f;
  f.emit({kPlayer, "idle", {{"media_title", "One"}}});
  f.source->next();  // play sent, next waiting
  f.source->set_status(HaStatus::logged_out);
  f.source->set_status(HaStatus::connected);  // a new login
  CHECK_FALSE(f.source->get_state().is_available);  // not the old song: none reported since
  f.emit({kPlayer, "playing", {{"media_title", "Other"}}});
  CHECK(f.source->get_state().title == "Other");
  CHECK(f.connection.calls.size() == 1);  // the waiting next was dropped
}

TEST_CASE("ha_media: a player without previous or volume_set says so") {
  SourceFixture f;
  f.emit(make_song());
  const int changes_before = f.changes;
  f.emit(make_song("playing", "134", kTenOClock, "0"));
  const media::MediaState state = f.source->get_state();
  CHECK(state.is_available);
  CHECK_FALSE(state.can_previous);
  CHECK_FALSE(state.can_set_volume);
  CHECK(f.changes == changes_before + 1);  // only the abilities changed
}

TEST_CASE("ha_media: position tick does not call on_changed") {
  SourceFixture f;
  f.emit(make_song());
  const int changes_before = f.changes;
  f.positions.clear();
  f.emit(make_song("playing", "150"));  // a seek: only media_position moved
  CHECK(f.changes == changes_before);
  CHECK(f.positions == std::vector<int32_t>{150});
  CHECK(f.source->get_state().position_s == 150);
  f.emit(make_song("playing", "150"));  // the same again (a resend): nothing
  CHECK(f.changes == changes_before);
  CHECK(f.positions.size() == 1);
}

TEST_CASE("ha_media: the position ticks once a second while playing, not while paused") {
  SourceFixture f;
  f.emit(make_song());
  const int changes_before = f.changes;
  f.positions.clear();
  f.advance_s(3);
  CHECK(f.positions == std::vector<int32_t>{135, 136, 137});
  CHECK(f.source->get_state().position_s == 137);
  CHECK(f.changes == changes_before);
  f.emit(make_song("paused", "137", "2026-11-13T10:00:03+00:00"));
  CHECK(f.changes == changes_before + 1);
  f.positions.clear();
  f.advance_s(5);
  CHECK(f.positions.empty());
  CHECK(f.source->get_state().position_s == 137);
}

TEST_CASE("ha_media: a tick at the duration tells the position once") {
  SourceFixture f;
  f.emit(make_song("playing", "240"));  // Home Assistant still says playing past the end
  f.positions.clear();
  f.advance_s(6);
  CHECK(f.positions == std::vector<int32_t>{241, 242, 243});
}

TEST_CASE("ha_media: the ticks stop while Home Assistant is unreachable") {
  SourceFixture f;
  f.emit(make_song());
  f.source->set_status(HaStatus::unreachable);
  f.positions.clear();
  f.advance_s(3);
  CHECK(f.positions.empty());
  f.source->set_status(HaStatus::connected);
  f.advance_s(1);
  CHECK(f.positions == std::vector<int32_t>{138});  // extrapolated from the report across the gap
}

TEST_CASE("ha_media: the position extrapolates from the report, a clock behind it counts as 0 s") {
  SourceFixture f;
  f.emit(make_song("playing", "134", "2026-11-13T10:00:10+00:00"));  // reported 10 s ahead of the clock
  CHECK(f.source->get_state().position_s == 134);
  f.emit(make_song("paused", "130"));
  f.clock.advance_s(60);
  CHECK(f.source->get_state().position_s == 130);  // paused: the reported position as it is
  f.emit(make_song("playing", "240"));  // reported at ten o'clock, the clock a minute on
  CHECK(f.source->get_state().position_s == 243);  // clamped to the duration
}

TEST_CASE("ha_media: next() calls media_player.media_next_track on the entity") {
  SourceFixture f;
  f.emit(make_song());
  f.source->next();
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].domain == "media_player");
  CHECK(f.connection.calls[0].service == "media_next_track");
  CHECK(f.connection.calls[0].entity_id == kPlayer);
}

TEST_CASE("ha_media: play_pause, previous and set_volume call the media player") {
  SourceFixture f;
  f.emit(make_song());
  f.source->play_pause();
  f.source->previous();
  f.source->set_volume(45);
  f.source->set_volume(120);
  REQUIRE(f.connection.calls.size() == 4);
  CHECK(f.connection.calls[0].service == "media_play_pause");
  CHECK(f.connection.calls[1].service == "media_previous_track");
  CHECK(f.connection.calls[2].service == "volume_set");
  CHECK(f.connection.calls[2].entity_id == kPlayer);
  CHECK(f.connection.calls[2].data_value == doctest::Approx(0.45));
  CHECK(f.connection.calls[3].data_value == doctest::Approx(1.0));  // clamped to 100 %
}

// GLOSSARY "Volume level" (owner 2026-12-29/30, NERV OS's control vs level): the level shown is the volume level
// entity's; a slide sets the volume control's, and the level shown stays the level entity's report, whatever it does.
TEST_CASE("ha_media: the level shows from the volume level, the slide goes to the volume control") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, {}, "media_player.helper", {}, "media_player.receiver"));
  CHECK(f.connection.watches.size() == 3);
  f.emit(make_song());
  f.emit({"media_player.helper", "on", {{"volume_level", "0.2"}, {"supported_features", "4"}}});  // VOLUME_SET
  f.emit({"media_player.receiver", "on", {{"volume_level", "0.62"}}});
  media::MediaState state = f.source->get_state();
  CHECK(state.volume_pct == 62);
  CHECK(state.can_set_volume);
  f.source->set_volume(50);
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].service == "volume_set");
  CHECK(f.connection.calls[0].entity_id == "media_player.helper");
  CHECK(f.connection.calls[0].data_value == doctest::Approx(0.5));
  f.emit({"media_player.helper", "on", {{"volume_level", "0.5"}, {"supported_features", "4"}}});
  CHECK(f.source->get_state().volume_pct == 62);  // the level entity's, not the control's
  // The level entity back to the volume control's own: its level shows.
  f.source->set_entities(make_watch(kPlayer, {}, "media_player.helper"));
  CHECK(f.connection.watches.size() == 2);
  f.emit({"media_player.helper", "on", {{"volume_level", "0.5"}, {"supported_features", "4"}}});
  CHECK(f.source->get_state().volume_pct == 50);
}

// Code review 2026-12-30: a Volume level that has not reported yet (or reports no volume_level) shows the Volume
// control's level, never 0 %, so a slide never starts from 0.
TEST_CASE("ha_media: until the volume level reports a level, the volume control's shows") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, {}, "media_player.helper", {}, "media_player.receiver"));
  f.emit(make_song());
  f.emit({"media_player.helper", "on", {{"volume_level", "0.3"}, {"supported_features", "4"}}});
  CHECK(f.source->get_state().volume_pct == 30);  // the level entity said nothing yet
  f.emit({"media_player.receiver", "on", {}});
  CHECK(f.source->get_state().volume_pct == 30);  // it reports, but no volume_level
  f.emit({"media_player.receiver", "on", {{"volume_level", "0.62"}}});
  CHECK(f.source->get_state().volume_pct == 62);
  f.emit({"media_player.helper", "on", {{"volume_level", "0.4"}, {"supported_features", "4"}}});
  CHECK(f.source->get_state().volume_pct == 62);  // the level entity's from then on
}

// GLOSSARY "Media entities" (owner 2026-12-29): what is shown comes from the media player, the commands go to the
// playback control, the volume to the volume control, whose level shows.
TEST_CASE("ha_media: play/pause, next and previous go to the playback control, the volume to the volume control") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, "media_player.group", "media_player.amp"));
  CHECK(f.connection.watches.size() == 3);  // each distinct entity once
  f.emit(make_song());
  f.emit({"media_player.group", "playing", {{"supported_features", "16"}}});
  f.emit({"media_player.amp", "on", {{"volume_level", "0.3"}, {"supported_features", "4"}}});
  const media::MediaState state = f.source->get_state();
  CHECK(state.title == "Midnight City");  // the media player's
  CHECK(state.volume_pct == 30);          // the volume control's
  CHECK(state.can_set_volume);
  CHECK(state.can_previous);              // the playback control's
  f.source->play_pause();
  f.source->next();
  f.source->previous();
  f.source->set_volume(60);
  REQUIRE(f.connection.calls.size() == 4);
  CHECK(f.connection.calls[0].service == "media_play_pause");
  CHECK(f.connection.calls[0].entity_id == "media_player.group");
  CHECK(f.connection.calls[1].service == "media_next_track");
  CHECK(f.connection.calls[1].entity_id == "media_player.group");
  CHECK(f.connection.calls[2].service == "media_previous_track");
  CHECK(f.connection.calls[2].entity_id == "media_player.group");
  CHECK(f.connection.calls[3].service == "volume_set");
  CHECK(f.connection.calls[3].entity_id == "media_player.amp");
  // The media player's own volume and features count no more.
  f.emit(make_song("playing", "140"));
  CHECK(f.source->get_state().volume_pct == 30);
}

TEST_CASE("ha_media: next on an idle playback control sends play there, then next once it plays") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, "media_player.group"));
  f.emit(make_song());  // the media player plays: the playback control's state decides
  f.emit({"media_player.group", "idle", {}});
  f.source->next();
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].service == "media_play");
  CHECK(f.connection.calls[0].entity_id == "media_player.group");
  f.connection.answer_call({});
  f.emit({"media_player.group", "playing", {}});
  REQUIRE(f.connection.calls.size() == 2);
  CHECK(f.connection.calls[1].service == "media_next_track");
  CHECK(f.connection.calls[1].entity_id == "media_player.group");
}

TEST_CASE("ha_media: one entity in two roles is one watch; a role moved back is watched again") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, "media_player.group", "media_player.group"));
  CHECK(f.connection.watches.size() == 2);
  f.emit(make_song());
  f.emit({"media_player.group", "playing", {{"volume_level", "0.2"}, {"supported_features", "4"}}});
  CHECK(f.source->get_state().volume_pct == 20);
  // Volume back to Same as media player: the group stays watched (the control), the player is watched again so its
  // level comes at once; until then none is shown.
  f.connection.watches.at(kPlayer).clear();  // to see the watch started again
  f.source->set_entities(make_watch(kPlayer, "media_player.group"));
  CHECK(f.connection.watches.size() == 2);
  CHECK(f.connection.watches.at(kPlayer).contains("media"));
  CHECK(f.source->get_state().volume_pct == 0);
  f.emit(make_song());
  CHECK(f.source->get_state().volume_pct == 45);
  CHECK(f.source->get_state().title == "Midnight City");  // the player's state was kept
  // Both back: only the player.
  f.source->set_entities(make_watch(kPlayer));
  CHECK(f.connection.watches.size() == 1);
}

TEST_CASE("ha_media: no player, no calls") {
  SourceFixture f{HaStatus::connected, false};
  f.source->play_pause();
  f.source->next();
  f.source->previous();
  f.source->set_volume(50);
  CHECK(f.connection.calls.empty());
}

TEST_CASE("ha_media: a failed call changes nothing") {
  SourceFixture f;
  f.emit(make_song());
  const int changes_before = f.changes;
  f.source->play_pause();
  f.connection.answer_call(std::unexpected(shared::Error::network_unreachable));
  CHECK(f.changes == changes_before);
  CHECK(f.source->get_state().is_playing);
}

TEST_CASE("ha_media: next on an idle media player sends play, then next once it plays") {
  SourceFixture f;
  f.emit({kPlayer, "idle", {{"media_title", "One"}}});
  f.source->next();
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].service == "media_play");
  f.connection.answer_call({});
  f.emit({kPlayer, "playing", {{"media_title", "One"}}});
  REQUIRE(f.connection.calls.size() == 2);
  CHECK(f.connection.calls[1].service == "media_next_track");
  f.emit({kPlayer, "playing", {{"media_title", "Two"}}});  // no second next
  CHECK(f.connection.calls.size() == 2);
}

TEST_CASE("ha_media: a next after play is dropped after kNextAfterPlayMs") {
  SourceFixture f;
  f.emit({kPlayer, "off", {}});
  f.source->next();
  f.clock.uptime_ms = home_assistant::kNextAfterPlayMs;
  f.emit({kPlayer, "playing", {}});
  CHECK(f.connection.calls.size() == 1);
}

TEST_CASE("ha_media: a failed play drops the next") {
  SourceFixture f;
  f.emit({kPlayer, "idle", {}});
  f.source->next();
  f.connection.answer_call(std::unexpected(shared::Error::network_unreachable));
  f.emit({kPlayer, "playing", {}});
  CHECK(f.connection.calls.size() == 1);
}

TEST_CASE("ha_media: set_entities moves the watch and tells a change") {
  SourceFixture f;
  CHECK(f.connection.watches.at(kPlayer).contains("media"));
  f.emit(make_song());
  const int changes_before = f.changes;
  f.source->set_entities(make_watch("media_player.l"));
  CHECK_FALSE(f.connection.watches.contains(kPlayer));
  CHECK(f.connection.watches.at("media_player.l").contains("media"));
  CHECK_FALSE(f.source->get_state().is_available);  // until the new player reports
  CHECK(f.changes == changes_before + 1);
  f.source->set_entities(make_watch("media_player.l"));  // the same: nothing
  CHECK(f.changes == changes_before + 1);
  f.source->set_entities({});
  CHECK(f.connection.watches.empty());
  CHECK(f.changes == changes_before + 1);  // nothing shown changed (it was not available)
}

TEST_CASE("ha_media: freed, it stops its watch and its ticks do nothing") {
  SourceFixture f;
  f.emit(make_song());
  f.source.reset();
  CHECK(f.connection.watches.empty());
  f.advance_s(2);
  CHECK(f.positions.empty());
}

// The rest alarm's announcement check (RestAlarmSender::get_speaker_content_id): the Alarm speaker's.
TEST_CASE("ha_media: the Alarm speaker's media_content_id as last reported, none while not available") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, {}, {}, kPlayer));  // Same as media player: one watch
  CHECK(f.connection.watches.size() == 1);
  CHECK(f.source->get_speaker_content_id(kPlayer).empty());
  EntityState song = make_song();
  song.attributes.emplace("media_content_id", "http://192.168.8.178:8787/api/v1/sounds/chime/10.wav");
  f.emit(song);
  CHECK(f.source->get_speaker_content_id(kPlayer) == "http://192.168.8.178:8787/api/v1/sounds/chime/10.wav");
  f.emit(make_song());
  CHECK(f.source->get_speaker_content_id(kPlayer).empty());
  f.emit(song);
  f.source->set_status(HaStatus::unreachable);
  CHECK(f.source->get_speaker_content_id(kPlayer).empty());
  f.source->set_status(HaStatus::connected);
  f.source->set_entities(make_watch(kPlayer));  // no Speaker rest alarm: no speaker
  CHECK(f.source->get_speaker_content_id(kPlayer).empty());
}

TEST_CASE("ha_media: an Alarm speaker of its own gets a watch of its own, without a media player too") {
  SourceFixture f(HaStatus::connected, false);
  f.source->set_entities({.media = {}, .speakers = {"media_player.kitchen"}});
  CHECK(f.connection.watches.size() == 1);
  EntityState kitchen{"media_player.kitchen", "playing", {{"media_content_id", "http://s/api/v1/sounds/bell/5.wav"}}};
  f.emit(kitchen);
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");
  CHECK_FALSE(f.source->get_state().is_available);  // no media player: MUSIC has none
  f.source->set_entities(make_watch(kPlayer, {}, {}, "media_player.kitchen"));
  CHECK(f.connection.watches.size() == 2);
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");  // its entity stayed
  EntityState song = make_song();
  song.attributes.emplace("media_content_id", "music");
  f.emit(song);
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");  // the player's is not it
}

// A sound played on one Alarm speaker is never stopped through another chosen during the ring.
TEST_CASE("ha_media: the content id only for the Alarm speaker watched now") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, {}, {}, "media_player.kitchen"));
  f.emit({"media_player.kitchen", "playing", {{"media_content_id", "http://s/api/v1/sounds/bell/5.wav"}}});
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");
  CHECK(f.source->get_speaker_content_id(kPlayer).empty());  // not the Alarm speaker
  f.source->set_entities(make_watch(kPlayer, {}, {}, "media_player.bedroom"));
  f.emit({"media_player.bedroom", "playing", {{"media_content_id", "http://s/api/v1/sounds/bell/5.wav"}}});
  CHECK(f.source->get_speaker_content_id("media_player.kitchen").empty());  // no longer the Alarm speaker
}

// The playback control and the media player swap entities: each role follows its entity, both watched again.
TEST_CASE("ha_media: the media player and the playback control swap entities") {
  SourceFixture f;
  f.source->set_entities(make_watch(kPlayer, "media_player.group"));
  f.emit(make_song());
  f.emit({"media_player.group", "idle", {{"media_title", "Other"}, {"supported_features", "0"}}});
  f.source->set_entities(make_watch("media_player.group", kPlayer));
  CHECK(f.connection.watches.size() == 2);
  CHECK_FALSE(f.source->get_state().is_available);  // the new player has not reported yet
  f.emit({"media_player.group", "idle", {{"media_title", "Other"}, {"supported_features", "0"}}});
  f.emit(make_song());
  const media::MediaState state = f.source->get_state();
  CHECK(state.title == "Other");  // the group's, now the media player
  CHECK(state.can_previous);      // kPlayer's PREVIOUS_TRACK, now the playback control
  f.source->next();
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].entity_id == kPlayer);
  CHECK(f.connection.calls[0].service == "media_next_track");  // kPlayer plays: no play first
}

// GLOSSARY "Media entities": an id that is not media_player.<[a-z0-9_]+> is never called ("all" is every player).
TEST_CASE("ha_media: an id that is not a media player's counts as not set") {
  home_assistant::HaSettings settings;
  settings.media_player = EntityOption{"media_player.lr", "Living room", ""};
  settings.media_control = EntityOption{"all", "All", ""};
  settings.media_volume = EntityOption{"media_player.a,media_player.b", "Both", ""};
  settings.rest_alarm_speakers = {EntityOption{"light.desk", "Desk", ""}};
  const home_assistant::MediaEntityIds ids = home_assistant::to_media_entity_ids(settings);
  CHECK(ids.control == "media_player.lr");
  CHECK(ids.volume == "media_player.lr");
  CHECK(home_assistant::get_alarm_speaker_ids(settings) == std::vector<std::string>{"media_player.lr"});
  settings.rest_alarm_speakers.push_back(EntityOption{"media_player.kitchen", "Kitchen", ""});
  CHECK(home_assistant::get_alarm_speaker_ids(settings) == std::vector<std::string>{"media_player.kitchen"});
  settings.rest_alarm_speakers.pop_back();
  settings.media_player = EntityOption{"all", "All", ""};
  CHECK(home_assistant::to_media_entity_ids(settings) == home_assistant::MediaEntityIds{});
  CHECK(home_assistant::get_alarm_speakers(settings).empty());
  CHECK_FALSE(home_assistant::has_media_player(settings));
  CHECK(home_assistant::is_media_player_id("media_player.kitchen_2"));
  CHECK_FALSE(home_assistant::is_media_player_id("media_player."));
  CHECK_FALSE(home_assistant::is_media_player_id("media_player.Kitchen"));
  CHECK_FALSE(home_assistant::is_media_player_id("media_player.a b"));
  CHECK_FALSE(home_assistant::is_media_player_id("media_player." + std::string(243, 'a')));  // 256 bytes
  CHECK(home_assistant::is_media_player_id("media_player." + std::string(242, 'a')));        // 255 bytes
}

// Several Alarm speakers (owner 2026-12-29): each is watched and reports its own content id; one still chosen keeps
// its report when another is added.
TEST_CASE("ha_media: several Alarm speakers, each with its own content id") {
  SourceFixture f;
  f.source->set_entities({.media = {}, .speakers = {"media_player.kitchen", "media_player.bedroom"}});
  CHECK(f.connection.watches.size() == 2);
  f.emit({"media_player.kitchen", "playing", {{"media_content_id", "http://s/api/v1/sounds/bell/5.wav"}}});
  f.emit({"media_player.bedroom", "playing", {{"media_content_id", "music"}}});
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");
  CHECK(f.source->get_speaker_content_id("media_player.bedroom") == "music");
  f.source->set_entities({.media = {}, .speakers = {"media_player.kitchen", "media_player.bedroom", "media_player.hall"}});
  CHECK(f.connection.watches.size() == 3);
  CHECK(f.source->get_speaker_content_id("media_player.kitchen") == "http://s/api/v1/sounds/bell/5.wav");  // kept
  CHECK(f.source->get_speaker_content_id("media_player.hall").empty());  // not reported yet
  f.source->set_entities({.media = {}, .speakers = {"media_player.hall"}});
  CHECK(f.source->get_speaker_content_id("media_player.kitchen").empty());  // no longer an Alarm speaker
  f.source->set_status(HaStatus::logged_out);
  f.source->set_status(HaStatus::connected);
  f.emit({"media_player.hall", "playing", {{"media_content_id", "http://s/api/v1/sounds/bell/5.wav"}}});
  CHECK(f.source->get_speaker_content_id("media_player.hall") == "http://s/api/v1/sounds/bell/5.wav");
}
