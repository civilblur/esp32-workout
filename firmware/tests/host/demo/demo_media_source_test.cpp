#include <doctest/doctest.h>

#include <memory>

#include "demo/demo_media_source.h"
#include "fakes/fake_scheduler.h"

TEST_CASE("demo media: starts with the mockup's song") {
  FakeScheduler scheduler;
  const demo::DemoMediaSource source{scheduler};
  const media::MediaState state = source.get_state();
  CHECK(state.is_available);
  CHECK(state.title == "Midnight City");
  CHECK(state.artist == "M83");
  CHECK(state.position_s == 134);
  CHECK(state.duration_s == 243);
  CHECK(state.volume_pct == 45);
  CHECK(state.is_playing);
  CHECK(state.can_previous);
  CHECK(state.has_volume);
  CHECK(state.can_step_volume);
}

TEST_CASE("demo media: the position moves each second only while playing") {
  FakeScheduler scheduler;
  demo::DemoMediaSource source{scheduler};
  int changes = 0;
  source.on_changed = [&] { ++changes; };
  scheduler.advance_ms(3000);
  CHECK(source.get_state().position_s == 137);
  CHECK(changes == 3);
  source.play_pause();
  CHECK_FALSE(source.get_state().is_playing);
  CHECK(changes == 4);
  scheduler.advance_ms(5000);
  CHECK(source.get_state().position_s == 137);
  CHECK(changes == 4);
  source.play_pause();
  scheduler.advance_ms(1000);
  CHECK(source.get_state().position_s == 138);
}

TEST_CASE("demo media: a volume step is 10 %, inside 0..100") {
  FakeScheduler scheduler;
  demo::DemoMediaSource source{scheduler};
  source.step_volume(true);
  CHECK(source.get_state().volume_pct == 55);
  for (int step = 0; step < 6; ++step) source.step_volume(true);
  CHECK(source.get_state().volume_pct == 100);
  for (int step = 0; step < 11; ++step) source.step_volume(false);
  CHECK(source.get_state().volume_pct == 0);
}

TEST_CASE("demo media: next and previous go round three songs") {
  FakeScheduler scheduler;
  demo::DemoMediaSource source{scheduler};
  source.next();
  const std::string second = source.get_state().title;
  CHECK(second != "Midnight City");
  CHECK(source.get_state().position_s == 0);
  source.next();
  CHECK(source.get_state().title != second);
  source.next();
  CHECK(source.get_state().title == "Midnight City");
  source.previous();
  CHECK(source.get_state().title != "Midnight City");
  source.next();
  CHECK(source.get_state().title == "Midnight City");
}

TEST_CASE("demo media: a song's end starts the next") {
  FakeScheduler scheduler;
  demo::DemoMediaSource source{scheduler};
  scheduler.advance_ms((243 - 134) * 1000);
  CHECK(source.get_state().title != "Midnight City");
  CHECK(source.get_state().position_s == 0);
}

TEST_CASE("demo media: a freed source leaves no job that touches it") {
  FakeScheduler scheduler;
  auto source = std::make_unique<demo::DemoMediaSource>(scheduler);
  source.reset();
  scheduler.advance_ms(5000);
  CHECK(scheduler.get_pending_count() == 0);
}
