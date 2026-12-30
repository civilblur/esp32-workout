// The live state decision (L1-L7) over the shared fixture, as the server and the web app run it.
#include "session/model/live_state.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/model/running_rest.h"
#include "live_fixture_support.h"
#include "session/model/session_rules.h"

using namespace live_fixture;

namespace {

std::optional<journal::RecordId> get_optional_id(const cJSON* object, const char* key) {
  if (object == nullptr || cJSON_IsNull(get(object, key))) return std::nullopt;
  return make_record_id(get_text(object, key));
}

// The decided session, field by field, against the fixture's object (null: no session).
void check_session(const std::optional<session::LiveState::Session>& got, const cJSON* want) {
  if (want == nullptr || cJSON_IsNull(want)) {
    CHECK_FALSE(got.has_value());
    return;
  }
  REQUIRE(got.has_value());
  CHECK(got->id.to_hex() == get_text(want, "id"));
  std::vector<std::string> twins;
  for (const auto& id : got->twins) twins.push_back(id.to_hex());
  std::vector<std::string> want_twins;
  const cJSON* twin = nullptr;
  cJSON_ArrayForEach(twin, get(want, "twins")) want_twins.push_back(twin->valuestring);
  CHECK(twins == want_twins);
  CHECK(got->routine_id == get_optional_id(want, "routine_id"));
  CHECK(got->variant_index == (is_null(want, "variant") ? -1 : static_cast<int32_t>(get_ms(want, "variant") - 1)));
  CHECK(got->started_at_ms == get_ms(want, "started_at_ms"));
  CHECK(got->ends_at_ms == get_ms(want, "ends_at_ms"));
  const cJSON* last = get(want, "last_set");
  CHECK(got->last_set_id.to_hex() == get_text(last, "id"));
  CHECK(got->last_exercise_id.to_hex() == get_text(last, "exercise_id"));
  CHECK(got->last_logged_at_ms == get_ms(last, "logged_at_ms"));
  const cJSON* rest = get(want, "rest");
  if (rest == nullptr || cJSON_IsNull(rest)) {
    CHECK_FALSE(got->rest_set_id.has_value());
  } else {
    CHECK(got->rest_set_id == get_optional_id(rest, "set_id"));
    CHECK(got->rest_ends_at_ms == get_ms(rest, "ends_at_ms"));
    CHECK(got->rest_total_ms == get_ms(rest, "total_ms"));
  }
  const cJSON* next = get(want, "next");
  if (next == nullptr || cJSON_IsNull(next)) {
    CHECK_FALSE(got->next_exercise_id.has_value());
  } else {
    CHECK(got->next_exercise_id == get_optional_id(next, "exercise_id"));
    CHECK(got->next_set_no == get_ms(next, "set_no"));
  }
}

int64_t gap_min_of(const cJSON* item) {
  return get(item, "gap_min") != nullptr ? get_ms(item, "gap_min") : 120;
}

}  // namespace

TEST_CASE("live_state.protocol_fixture_state_cases") {
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "state_cases")) {
    CAPTURE(get_text(item, "name"));
    World world{gap_min_of(item)};
    world.apply(get(item, "records"));
    const auto live = app::decide_live_state(world.finish(), get_ms(item, "now_ms"));
    check_session(live.session, get(item, "session"));
    CHECK(live.db_id.empty());
    CHECK(live.change_no == 0);
  }
}

TEST_CASE("live_state.protocol_fixture_twin_cases") {
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "twin_cases")) {
    CAPTURE(get_text(item, "name"));
    World world{gap_min_of(item)};
    const cJSON* session = nullptr;
    unsigned n = 0;
    cJSON_ArrayForEach(session, get(item, "sessions")) {
      const std::string id = get_text(session, "id");
      const std::string routine =
          is_null(session, "routine_id") ? "null" : "\"" + get_text(session, "routine_id") + "\"";
      world.store.apply(make_record(R"({"id":")" + id + R"(","kind":"session","changed_at_ms":0,"data":{"routine_id":)" +
                                    routine + R"(,"variant":1,"started_at_ms":)" +
                                    std::to_string(get_ms(session, "started_at_ms")) + R"(,"day":"2026-12-21"}})"));
      const std::string at = std::to_string(get_ms(session, "last_set_ms"));
      world.store.apply(make_record(R"({"id":")" + hex("5e", ++n) + R"(","kind":"set","changed_at_ms":)" + at +
                                    R"(,"data":{"session_id":")" + id + R"(","exercise_id":")" + hex("e", 1) +
                                    R"(","set_no":1,"weight_g":50000,"reps":10,"logged_at_ms":)" + at + "}}"));
    }
    const auto live = app::decide_live_state(world.finish(), get_ms(item, "now_ms"));
    REQUIRE(live.session.has_value());
    CHECK(live.session->id.to_hex() == get_text(item, "canonical_id"));
    std::vector<std::string> twins;
    for (const auto& id : live.session->twins) twins.push_back(id.to_hex());
    std::vector<std::string> want;
    const cJSON* twin = nullptr;
    cJSON_ArrayForEach(twin, get(item, "twins")) want.push_back(twin->valuestring);
    CHECK(twins == want);
  }
}

TEST_CASE("live_state.protocol_fixture_next_cases") {
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "next_cases")) {
    CAPTURE(get_text(item, "name"));
    std::vector<session::NextRow> rows;
    const cJSON* row = nullptr;
    cJSON_ArrayForEach(row, get(item, "rows")) {
      rows.push_back({.exercise_id = make_record_id(get_text(row, "exercise_id")),
                      .done = static_cast<int32_t>(get_ms(row, "done")),
                      .sets = static_cast<int32_t>(get_ms(row, "sets")),
                      .is_hidden = cJSON_IsTrue(get(row, "hidden")) != 0});
    }
    CHECK(session::find_next_exercise(rows, make_record_id(get_text(item, "last_exercise_id"))) ==
          get_optional_id(item, "next"));
  }
}

TEST_CASE("live_state.protocol_fixture_join_cases") {
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "join_cases")) {
    CAPTURE(get_text(item, "name"));
    std::optional<session::LiveState::Session> live;
    const cJSON* object = get(item, "live");
    if (!cJSON_IsNull(object)) {
      live.emplace();
      live->id = make_record_id(get_text(object, "id"));
      live->routine_id = get_optional_id(object, "routine_id");
    }
    CHECK(session::find_session_to_join(live, get_optional_id(item, "running_of_routine"),
                                        get_optional_id(item, "routine_id")) == get_optional_id(item, "joins"));
  }
}
