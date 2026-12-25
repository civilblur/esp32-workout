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
          .volume_pct = 45};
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
