#include <doctest/doctest.h>

#include "media/service/no_media_source.h"
#include "media/ui/media_view.h"

namespace {

media::MediaState make_state() {
  return {.is_available = true,
          .title = "Midnight City",
          .artist = "M83",
          .is_playing = true,
          .position_s = 134,
          .duration_s = 243,
          .volume_pct = 45,
          .has_volume = true,
          .can_step_volume = true};
}

}  // namespace

TEST_CASE("media view: the song, the times, the volume") {
  const media::ui::MediaView view = media::ui::make_media_view(make_state());
  CHECK(view.is_available);
  CHECK(view.title == "Midnight City");
  CHECK(view.artist == "M83");
  CHECK(view.position == "02:14");
  CHECK(view.duration == "04:03");
  CHECK(view.position_permille == 551);
  CHECK(view.volume_label == "Volume");
  CHECK(view.volume == "45 %");
  CHECK(view.volume_pct == 45);
  CHECK(view.volume_segments == 5);  // of 10, to the nearest
  CHECK_FALSE(view.is_volume_dim);
  CHECK(view.unavailable.empty());
}

TEST_CASE("media view: playing and paused") {
  media::MediaState state = make_state();
  CHECK(media::ui::make_media_view(state).status == "Playing");
  CHECK(media::ui::make_media_view(state).is_playing);
  state.is_playing = false;
  CHECK(media::ui::make_media_view(state).status == "Paused");
  CHECK_FALSE(media::ui::make_media_view(state).is_playing);
}

TEST_CASE("media view: what a player gets wrong stays in range") {
  media::MediaState state = make_state();
  state.position_s = 300;
  state.volume_pct = 130;
  CHECK(media::ui::make_media_view(state).position == "04:03");
  CHECK(media::ui::make_media_view(state).position_permille == 1000);
  CHECK(media::ui::make_media_view(state).volume == "100 %");
  state.position_s = -5;
  state.duration_s = 0;
  CHECK(media::ui::make_media_view(state).position == "00:00");
  CHECK(media::ui::make_media_view(state).position_permille == 0);
}

TEST_CASE("media view: no player") {
  const media::NoMediaSource source;
  const media::ui::MediaView view = media::ui::make_media_view(source.get_state());
  CHECK_FALSE(view.is_available);
  CHECK_FALSE(view.is_playing);
  CHECK(view.unavailable == "Music controls come with Home Assistant");
  CHECK(view.title.empty());
  CHECK(view.position_permille == 0);
  // No numbers that would read as a player's.
  CHECK(view.position.empty());
  CHECK(view.duration.empty());
  CHECK(view.volume.empty());
}

TEST_CASE("media view: why there is no player, in warn only when Home Assistant can't be reached") {
  const media::MediaState none;
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::unreachable).unavailable == "Can't reach Home Assistant");
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::unreachable).is_unavailable_warn);
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::logged_out).unavailable ==
        "Log in to Home Assistant first");
  CHECK_FALSE(media::ui::make_media_view(none, media::ui::MediaOff::logged_out).is_unavailable_warn);
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::connecting).unavailable == "Connecting");
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::unavailable).unavailable == "Unavailable");
  CHECK(media::ui::make_media_view(none, media::ui::MediaOff::not_set_up).unavailable ==
        "Music controls come with Home Assistant");
  // A player shows whatever the reason would have been.
  CHECK(media::ui::make_media_view(make_state(), media::ui::MediaOff::unreachable).unavailable.empty());
}

TEST_CASE("media view: a player without previous or a volume step") {
  media::MediaState state = make_state();
  state.can_previous = true;
  CHECK(media::ui::make_media_view(state).is_previous_shown);
  CHECK(media::ui::make_media_view(state).can_step_volume);
  state.can_previous = false;
  state.can_step_volume = false;
  const media::ui::MediaView view = media::ui::make_media_view(state);
  CHECK_FALSE(view.is_previous_shown);
  CHECK_FALSE(view.can_step_volume);
  CHECK(view.volume == "45 %");  // the value stays, dim
  CHECK(view.is_volume_dim);
  // Without a player previous shows, off, as next does.
  CHECK(media::ui::make_media_view(media::MediaState{}).is_previous_shown);
}

// GLOSSARY "Volume buttons": only the level Home Assistant reports; muted, the level stays lit, dim.
TEST_CASE("media view: the volume buttons' level: muted, and none reported") {
  media::MediaState state = make_state();
  state.is_muted = true;
  media::ui::MediaView view = media::ui::make_media_view(state);
  CHECK(view.volume == "Muted");
  CHECK(view.volume_segments == 5);
  CHECK(view.is_volume_dim);
  state.is_muted = false;
  state.has_volume = false;
  view = media::ui::make_media_view(state);
  CHECK(view.volume == "–");
  CHECK(view.volume_segments == 0);
}
