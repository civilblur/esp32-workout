#include "session/model/rest_timer.h"

#include <doctest/doctest.h>

using session::get_rest;

namespace {
constexpr int64_t kSet = 1798100000000;
}

TEST_CASE("rest_timer.counts_down") {
  const auto rest = get_rest(kSet, 90, 0, kSet + 38'000);
  CHECK(rest.is_shown);
  CHECK_FALSE(rest.is_over);
  CHECK(rest.seconds == 52);
  CHECK(rest.permille == 422);
  CHECK(get_rest(kSet, 90, 0, kSet + 38'500).seconds == 52);  // a started second still counts
  CHECK(get_rest(kSet, 90, 0, kSet).seconds == 90);
}

TEST_CASE("rest_timer.counts_up_when_over") {
  const auto rest = get_rest(kSet, 90, 0, kSet + 98'000);
  CHECK(rest.is_shown);
  CHECK(rest.is_over);
  CHECK(rest.seconds == 8);
  CHECK(rest.permille == 1000);
  const auto end = get_rest(kSet, 90, 0, kSet + 90'000);
  CHECK(end.is_over);
  CHECK(end.seconds == 0);
}

TEST_CASE("rest_timer.extra_time_moves_the_end") {
  const auto rest = get_rest(kSet, 90, session::kRestStepS, kSet + 98'000);
  CHECK_FALSE(rest.is_over);
  CHECK(rest.seconds == 52);
  CHECK(rest.permille == 653);
}

TEST_CASE("rest_timer.hidden_long_after_the_end") {
  CHECK(get_rest(kSet, 90, 0, kSet + 689'000).is_shown);
  CHECK(get_rest(kSet, 90, 0, kSet + 689'000).seconds == 599);
  CHECK_FALSE(get_rest(kSet, 90, 0, kSet + 690'000).is_shown);
  CHECK(get_rest(kSet, 90, 60, kSet + 690'000).is_shown);
}

TEST_CASE("rest_timer.a_clock_set_back_and_no_rest") {
  CHECK(get_rest(kSet, 90, 0, kSet - 5000).seconds == 90);
  CHECK(get_rest(kSet, 0, 0, kSet).is_over);
  CHECK(get_rest(kSet, 0, 0, kSet).permille == 1000);
}
