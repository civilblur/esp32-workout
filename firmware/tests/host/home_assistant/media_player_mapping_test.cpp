// Copied from esp32-music-display tests/host/home_assistant/ha_media_source_test.cpp at a4cb6b61; changed: only the
// mapping's own cases, on home_assistant's types (no cover, no volume entities)
#include "home_assistant/model/media_player_mapping.h"

#include <doctest/doctest.h>

#include <cstdint>

using home_assistant::NowPlaying;
using home_assistant::PlaybackState;

namespace {
constexpr int64_t kTenOClockS = 1794564000;  // 2026-11-13T10:00:00Z
}

TEST_CASE("parse_iso8601_utc reads Home Assistant's format with microseconds") {
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T10:00:00.123456+00:00") == kTenOClockS);
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T10:00:59.999999+00:00") == kTenOClockS + 59);
}

TEST_CASE("parse_iso8601_utc reads a Z offset") {
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T10:00:00Z") == kTenOClockS);
  CHECK(home_assistant::parse_iso8601_utc("1970-01-01T00:00:00Z") == 0);
  CHECK(home_assistant::parse_iso8601_utc("2024-02-29T23:59:59Z") == 1709251199);
}

TEST_CASE("parse_iso8601_utc applies other offsets") {
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T12:00:00+02:00") == kTenOClockS);
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T04:30:00-05:30") == kTenOClockS);
  CHECK(home_assistant::parse_iso8601_utc("2026-11-13T12:00:00.5+0200") == kTenOClockS);
}

TEST_CASE("parse_iso8601_utc rejects malformed text") {
  for (const char* text : {"", "garbage", "2026-11-13", "2026-11-13T10:00:00", "2026-11-13T10:00Z",
                           "2026-13-01T00:00:00Z", "2026-02-30T00:00:00Z", "2026-11-13T24:00:00Z",
                           "2026-11-13T10:60:00Z", "2026-11-13T10:00:00+25:00", "2026-11-13T10:00:00Zx",
                           "2026-11-13T10:00:00.Z", "2026-11-13X10:00:00Z", "2026-1-13T10:00:00Z",
                           "2026-11-13T10:00:00+02"}) {
    CAPTURE(text);
    CHECK_FALSE(home_assistant::parse_iso8601_utc(text).has_value());
  }
}

TEST_CASE("make_now_playing maps Home Assistant states and attributes") {
  const home_assistant::EntityState entity{"media_player.k", "buffering",
                                           {{"media_title", "One"},
                                            {"media_album_artist", "Band"},
                                            {"friendly_name", "Kitchen"},
                                            {"media_position", "30.5"},
                                            {"media_duration", "120"},
                                            {"media_position_updated_at", "2026-11-13T10:00:00.123456+00:00"}}};
  const NowPlaying now_playing = home_assistant::make_now_playing(entity);
  CHECK(now_playing.state == PlaybackState::playing);
  CHECK(now_playing.artist == "Band");
  CHECK(now_playing.title == "One");
  CHECK(now_playing.player_name == "Kitchen");
  CHECK(now_playing.position_s == 30.5);
  CHECK(now_playing.duration_s == 120.0);
  CHECK(now_playing.position_updated_at_s == kTenOClockS);
  CHECK(home_assistant::make_now_playing({"media_player.k", "standby", {}}).state == PlaybackState::off);
  CHECK(home_assistant::make_now_playing({"media_player.k", "unknown", {}}).player_name == "media_player.k");
}

TEST_CASE("make_playback_call maps commands to media_player services") {
  const auto call = home_assistant::make_playback_call("media_player.k", home_assistant::PlaybackCommand::play_pause);
  CHECK(call.domain == "media_player");
  CHECK(call.service == "media_play_pause");
  CHECK(call.entity_id == "media_player.k");
  CHECK(home_assistant::make_playback_call("x", home_assistant::PlaybackCommand::next_track).service == "media_next_track");
  CHECK(home_assistant::make_playback_call("x", home_assistant::PlaybackCommand::previous_track).service ==
        "media_previous_track");
}

TEST_CASE("make_volume_state reads the level, the mute and whether the volume can step") {
  const home_assistant::VolumeState volume = home_assistant::make_volume_state(
      {"media_player.k", "playing",
       {{"volume_level", "0.456"}, {"is_volume_muted", "true"}, {"supported_features", "4"}}});
  CHECK(volume.level_pct == 46);
  CHECK(volume.is_muted);
  CHECK(volume.can_step);
  const home_assistant::VolumeState no_volume =
      home_assistant::make_volume_state({"media_player.radio", "off", {{"supported_features", "1"}}});
  CHECK_FALSE(no_volume.level_pct.has_value());
  CHECK_FALSE(no_volume.can_step);
}
