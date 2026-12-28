// app::ui::TriggerTaps (GLOSSARY "Trigger tap"; final 6c review M7): what a screen shows of each trigger button's tap
// over a real trigger::TriggerService on a fake connection: sending until the answer, done for 2 s or failed for 4 s,
// then idle; no second send while one is on its way; an older tap's end never ends a newer tap; not connected →
// failed at once, nothing sent.
#include "app/ui/trigger_taps.h"

#include <doctest/doctest.h>

#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"

using home_assistant::HaStatus;
using media::ui::TriggerTap;

namespace {

journal::RecordId make_button_id(uint8_t last) {
  journal::RecordId id;
  id.bytes.back() = last;
  return id;
}

struct Rig {
  FakeHaConnection connection;
  MemoryKvStore store;
  FakeScheduler scheduler;
  trigger::TriggerService service{connection, store, scheduler};
  int32_t change_count = 0;
  app::ui::TriggerTaps taps{service, connection, scheduler, [this] { ++change_count; }};
  trigger::TriggerButton gym{.id = make_button_id(1), .label = "Gym playlist", .entity_id = "script.workout_playlist"};
  trigger::TriggerButton shuffle{.id = make_button_id(2), .label = "Shuffle", .entity_id = "script.shuffle_playlist"};

  Rig() { connection.status = HaStatus::connected; }

  TriggerTap phase_of(const trigger::TriggerButton& button) const { return taps.get_state(button.id).phase; }
};

}  // namespace

TEST_CASE("trigger taps: done shows 2 s then idle; nothing done before the answer") {
  Rig rig;
  rig.taps.tap(rig.gym);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::sending);
  REQUIRE(rig.connection.calls.size() == 1);
  rig.scheduler.advance_ms(5'000);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::sending);  // no answer yet
  rig.connection.answer_call({});
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::done);
  rig.scheduler.advance_ms(trigger::ui::kTapDoneMs - 1);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::done);
  rig.scheduler.advance_ms(1);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::idle);
  CHECK(rig.taps.get_states().empty());
  rig.scheduler.run_due();  // the screen is told on the next loop turn
  CHECK(rig.change_count == 3);  // sending, done, idle
}

TEST_CASE("trigger taps: failed shows 4 s then idle") {
  Rig rig;
  rig.taps.tap(rig.gym);
  rig.connection.answer_call(std::unexpected(shared::Error::remote_rejected));
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
  CHECK(rig.taps.get_state(rig.gym.id).error == shared::Error::remote_rejected);
  rig.scheduler.advance_ms(trigger::ui::kTapFailedMs - 1);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
  rig.scheduler.advance_ms(1);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::idle);
}

TEST_CASE("trigger taps: no answer in 10 s fails as timed out") {
  Rig rig;
  rig.taps.tap(rig.gym);
  rig.scheduler.advance_ms(trigger::kTriggerAnswerMs);
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
  CHECK(rig.taps.get_state(rig.gym.id).error == shared::Error::timed_out);
}

TEST_CASE("trigger taps: a second tap while sending sends nothing; another button still sends") {
  Rig rig;
  rig.taps.tap(rig.gym);
  rig.taps.tap(rig.gym);
  CHECK(rig.connection.calls.size() == 1);
  rig.taps.tap(rig.shuffle);
  CHECK(rig.connection.calls.size() == 2);
  CHECK(rig.phase_of(rig.shuffle) == TriggerTap::sending);
  CHECK(rig.taps.get_states().size() == 2);
  CHECK(rig.taps.get_states().back().id == rig.shuffle.id);  // the latest last
}

TEST_CASE("trigger taps: an answer after a newer tap is ignored; the older tap's end leaves the newer one") {
  Rig rig;
  rig.taps.tap(rig.gym);
  rig.connection.answer_call({});
  rig.scheduler.run_due();
  REQUIRE(rig.phase_of(rig.gym) == TriggerTap::done);
  rig.scheduler.advance_ms(1'000);
  rig.taps.tap(rig.gym);  // tapped again while Done shows: a newer tap
  CHECK(rig.connection.calls.size() == 2);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::sending);
  rig.scheduler.advance_ms(1'000);  // the first tap's 2 s end
  CHECK(rig.phase_of(rig.gym) == TriggerTap::sending);
  rig.connection.answer_call(std::unexpected(shared::Error::remote_rejected));
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
  // A second answer (a run started elsewhere answering late) finds nothing sending: ignored.
  rig.taps.show_answer(rig.gym.id, {});
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
  rig.scheduler.advance_ms(trigger::ui::kTapFailedMs);
  CHECK(rig.phase_of(rig.gym) == TriggerTap::idle);
}

TEST_CASE("trigger taps: offline fails at once, nothing sent") {
  for (const HaStatus status : {HaStatus::unreachable, HaStatus::connecting, HaStatus::logged_out}) {
    CAPTURE(static_cast<int>(status));
    Rig rig;
    rig.connection.status = status;
    rig.taps.tap(rig.gym);
    rig.scheduler.run_due();
    CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
    CHECK(rig.taps.get_state(rig.gym.id).error ==
          (status == HaStatus::logged_out ? shared::Error::auth_rejected : shared::Error::network_unreachable));
    CHECK(rig.connection.calls.empty());
    rig.scheduler.advance_ms(trigger::ui::kTapFailedMs);
    CHECK(rig.phase_of(rig.gym) == TriggerTap::idle);
  }
}

TEST_CASE("trigger taps: a run started elsewhere shows as a tap") {
  Rig rig;
  rig.taps.show_sending(rig.gym);  // auto workout music (R44)
  CHECK(rig.phase_of(rig.gym) == TriggerTap::sending);
  rig.taps.tap(rig.gym);  // sending: the run's answer comes first
  CHECK(rig.connection.calls.empty());
  rig.taps.show_answer(rig.gym.id, std::unexpected(shared::Error::network_unreachable));
  rig.scheduler.run_due();
  CHECK(rig.phase_of(rig.gym) == TriggerTap::failed);
}

TEST_CASE("trigger taps: an answer after the taps are freed does nothing") {
  FakeHaConnection connection;
  connection.status = HaStatus::connected;
  MemoryKvStore store;
  FakeScheduler scheduler;
  trigger::TriggerService service{connection, store, scheduler};
  {
    app::ui::TriggerTaps taps{service, connection, scheduler, {}};
    taps.tap({.id = make_button_id(1), .label = "Gym", .entity_id = "script.workout_playlist"});
  }
  connection.answer_call({});
  scheduler.advance_ms(trigger::kTriggerAnswerMs);  // the posted jobs see the taps gone
  CHECK(scheduler.get_pending_count() == 0);
}
