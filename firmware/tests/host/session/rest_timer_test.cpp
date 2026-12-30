#include "session/model/rest_timer.h"

#include <doctest/doctest.h>

#include <limits>
#include <vector>

#include "history_test_support.h"
#include "live_fixture_support.h"

using session::get_rest;
using session::get_rest_end_ms;

namespace {
constexpr int64_t kSet = 1798100000000;
}

TEST_CASE("rest_timer.counts_down") {
  const auto rest = get_rest(kSet + 90'000, 90, kSet + 38'000);
  CHECK(rest.is_shown);
  CHECK_FALSE(rest.is_over);
  CHECK(rest.seconds == 52);
  CHECK(rest.permille == 422);
  CHECK(get_rest(kSet + 90'000, 90, kSet + 38'500).seconds == 52);  // a started second still counts
  CHECK(get_rest(kSet + 90'000, 90, kSet).seconds == 90);
}

TEST_CASE("rest_timer.counts_up_when_over") {
  const auto rest = get_rest(kSet + 90'000, 90, kSet + 98'000);
  CHECK(rest.is_shown);
  CHECK(rest.is_over);
  CHECK(rest.seconds == 8);
  CHECK(rest.permille == 1000);
  const auto end = get_rest(kSet + 90'000, 90, kSet + 90'000);
  CHECK(end.is_over);
  CHECK(end.seconds == 0);
}

TEST_CASE("rest_timer.extra_time_moves_the_end") {
  const auto rest = get_rest(kSet + 150'000, 90 + session::kRestStepS, kSet + 98'000);
  CHECK_FALSE(rest.is_over);
  CHECK(rest.seconds == 52);
  CHECK(rest.permille == 653);
}

TEST_CASE("rest_timer.hidden_long_after_the_end") {
  CHECK(get_rest(kSet + 90'000, 90, kSet + 689'000).is_shown);
  CHECK(get_rest(kSet + 90'000, 90, kSet + 689'000).seconds == 599);
  CHECK_FALSE(get_rest(kSet + 90'000, 90, kSet + 690'000).is_shown);
  CHECK(get_rest(kSet + 150'000, 150, kSet + 690'000).is_shown);
}

TEST_CASE("rest_timer.a_clock_set_back_and_no_rest") {
  CHECK(get_rest(kSet + 90'000, 90, kSet - 5000).seconds == 90);
  CHECK(get_rest(kSet, 0, kSet).is_over);
  CHECK(get_rest(kSet, 0, kSet).permille == 1000);
}

TEST_CASE("rest_timer.the_end_is_the_sets_time_and_rest_unless_the_record_names_that_set") {
  const session::LoggedSet last{.id = test_support::make_id(1), .logged_at_ms = kSet};
  CHECK(get_rest_end_ms(std::nullopt, {}, last, 90) == kSet + 90'000);
  CHECK(get_rest_end_ms(session::RestEnd{last.id, kSet + 150'000}, {}, last, 90) == kSet + 150'000);
  // Another set's rest (an earlier one, or one undone since) is ignored.
  CHECK(get_rest_end_ms(session::RestEnd{test_support::make_id(2), kSet + 150'000}, {}, last, 90) == kSet + 90'000);
}

TEST_CASE("rest_timer.one_more_minute_from_the_current_end") {
  const session::LoggedSet last{.id = test_support::make_id(1), .logged_at_ms = kSet};
  const session::RestEnd once = session::add_rest_step(std::nullopt, last, 90);
  CHECK(once == session::RestEnd{last.id, kSet + 150'000});
  CHECK(session::add_rest_step(once, last, 90) == session::RestEnd{last.id, kSet + 210'000});
  CHECK(session::add_rest_step(session::RestEnd{test_support::make_id(2), kSet + 999'000}, last, 90) == once);
}

// The rest's whole length, the line's full width. A pulled end can be anything a record holds.
TEST_CASE("rest_timer.the_total_runs_from_the_set_to_the_end") {
  const session::LoggedSet last{.id = test_support::make_id(1), .logged_at_ms = kSet};
  CHECK(session::get_rest_total_s(kSet + 150'000, last) == 150);
  CHECK(session::get_rest_total_s(kSet + 150'001, last) == 151);  // never less than the end
  CHECK(session::get_rest_total_s(kSet - 5000, last) == 0);
  CHECK(session::get_rest_total_s(9'007'199'254'740'992, last) == std::numeric_limits<int32_t>::max());
}

// The shared live state fixture's readout cases: the same seconds and permille as the web app.
TEST_CASE("rest_timer.protocol_fixture_readout_cases") {
  using namespace live_fixture;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "readout_cases")) {
    CAPTURE(get_text(item, "name"));
    const auto rest = get_rest(get_ms(item, "end_ms"), static_cast<int32_t>(get_ms(item, "total_s")),
                               get_ms(item, "now_ms"));
    CHECK(rest.is_shown == cJSON_IsTrue(get(item, "shown")));
    if (!rest.is_shown) continue;
    CHECK(rest.is_over == cJSON_IsTrue(get(item, "over")));
    CHECK(rest.seconds == get_ms(item, "seconds"));
    CHECK(rest.permille == get_ms(item, "permille"));
  }
}

// L3: the set's time, its rest and every shown change for it; legacy `rest` only above that, and only for the set.
TEST_CASE("rest_timer.the_end_sums_the_changes_for_the_set") {
  const session::LoggedSet last{.id = test_support::make_id(1), .logged_at_ms = kSet};
  const session::RestChange one{.id = test_support::make_id(10), .set_id = last.id, .add_ms = 60'000};
  const session::RestChange hidden{.id = test_support::make_id(11), .set_id = last.id, .add_ms = 60'000,
                                   .is_hidden = true};
  const std::vector<session::RestChange> changes{one, hidden};
  CHECK(get_rest_end_ms(std::nullopt, changes, last, 90) == kSet + 150'000);
  CHECK(get_rest_end_ms(session::RestEnd{last.id, kSet + 200'000}, changes, last, 90) == kSet + 200'000);
  CHECK(get_rest_end_ms(session::RestEnd{last.id, kSet + 100'000}, changes, last, 90) == kSet + 150'000);
  CHECK(get_rest_end_ms(session::RestEnd{test_support::make_id(2), kSet + 900'000}, {}, last, 90) == kSet + 90'000);
  // Out of the records rules' ranges: a rest to 600 s, a change to 1000-600000 ms; no overflow.
  CHECK(get_rest_end_ms(std::nullopt, {}, last, std::numeric_limits<int32_t>::max()) == kSet + 600'000);
  const session::RestChange huge{.id = test_support::make_id(12), .set_id = last.id,
                                 .add_ms = std::numeric_limits<int32_t>::max()};
  const session::RestChange tiny{.id = test_support::make_id(13), .set_id = last.id, .add_ms = -5};
  const std::vector<session::RestChange> odd{huge, tiny};
  CHECK(get_rest_end_ms(std::nullopt, odd, last, -10) == kSet + 601'000);
}
