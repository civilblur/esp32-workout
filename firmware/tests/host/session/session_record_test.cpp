#include "session/model/session_record.h"

#include <doctest/doctest.h>

#include <string>

#include "record_test_support.h"
#include "shared/model/json.h"

using test_support::read_fixture;
using test_support::with_data;

namespace {

void check_invalid(const char* kind_name, const std::string& data, auto decode) {
  CAPTURE(data);
  const auto value = decode(with_data(read_fixture(kind_name), data));
  REQUIRE_FALSE(value.has_value());
  CHECK(value.error() == shared::Error::protocol_invalid);
}

// The fixture's data without one key.
std::string without(const char* kind_name, const char* key) {
  const auto json = shared::parse_json(read_fixture(kind_name).data);
  REQUIRE(json.has_value());
  cJSON_DeleteItemFromObjectCaseSensitive(json->get(), key);
  return shared::to_json_text(**json);
}

// Both texts have `key`, with equal values.
bool has_same_value(const std::string& data, const std::string& other, const char* key) {
  const auto first = shared::parse_json(data);
  const auto second = shared::parse_json(other);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  const cJSON* value = cJSON_GetObjectItemCaseSensitive(first->get(), key);
  return value != nullptr && cJSON_Compare(value, cJSON_GetObjectItemCaseSensitive(second->get(), key), true);
}

}  // namespace

TEST_CASE("session_record.round_trips") {
  test_support::check_round_trip(journal::RecordKind::session, session::decode_session, session::encode_session_data);
  test_support::check_round_trip(journal::RecordKind::set, session::decode_set, session::encode_set_data);
  // protocol/fixtures has these two beside the seeds
  test_support::check_round_trip(journal::RecordKind::weight_plate, session::decode_weight_plate,
                                 session::encode_weight_plate_data);
  test_support::check_round_trip(journal::RecordKind::handle, session::decode_handle, session::encode_handle_data);
}

// A synced plate record may hold any number (security review): a weight no plate can be reads as 0, which the dumbbell
// view leaves out (never a real 100 kg plate), and the count is held to the most.
TEST_CASE("session_record.weight_plate_out_of_range") {
  const auto record = read_fixture("weight_chip");
  const auto huge = session::decode_weight_plate(with_data(record, R"({"weight_g":2000000000,"count":2000000000})"));
  REQUIRE(huge.has_value());
  CHECK(huge->weight_g == 0);
  CHECK(huge->count == session::kMaxPlateCount);
  const auto most = session::decode_weight_plate(with_data(record, R"({"weight_g":100000,"count":1000})"));
  REQUIRE(most.has_value());
  CHECK(most->weight_g == session::kMaxPlateWeightG);
  CHECK(most->count == session::kMaxPlateCount);
  const auto negative = session::decode_weight_plate(with_data(record, R"({"weight_g":-500,"count":-3})"));
  REQUIRE(negative.has_value());
  CHECK(negative->weight_g == 0);
  CHECK(negative->count == 0);
}

// A handle whose weight no handle can be is none you can load with: weight and count 0 (never a real 100 kg handle).
TEST_CASE("session_record.handle_out_of_range") {
  const auto record = read_fixture("handle");
  const auto huge = session::decode_handle(with_data(record, R"({"name":"h","weight_g":2000000000,"count":2})"));
  REQUIRE(huge.has_value());
  CHECK(huge->weight_g == 0);
  CHECK(huge->count == 0);
  const auto many = session::decode_handle(with_data(record, R"({"name":"h","weight_g":1250,"count":2000000000})"));
  REQUIRE(many.has_value());
  CHECK(many->weight_g == 1250);
  CHECK(many->count == session::kMaxHandleCount);
  const auto negative = session::decode_handle(with_data(record, R"({"name":"h","weight_g":-1250,"count":2})"));
  REQUIRE(negative.has_value());
  CHECK(negative->weight_g == 0);
  CHECK(negative->count == 0);
}

TEST_CASE("session_record.session_fields") {
  auto record = read_fixture("session");
  record.is_approx = true;
  auto value = session::decode_session(record);
  REQUIRE(value.has_value());
  CHECK(value->id == record.id);
  CHECK(value->routine_id->to_hex() == "1a09f4c29bea4781fd72169b600ea0cd");
  CHECK(value->variant_index == 0);  // the record's "variant": 1
  CHECK(value->started_at_ms == 1797872400000);
  CHECK(value->day == calendar::Date{2026, 12, 21});
  CHECK(value->is_approximate);
  CHECK(value->changed_at_ms == 1797872400000);
  CHECK(session::encode_session_data(*value) ==
        R"({"routine_id":"1a09f4c29bea4781fd72169b600ea0cd","variant":1,"started_at_ms":1797872400000,"day":"2026-12-21"})");

  const auto free = session::decode_session(with_data(record, R"({"routine_id":null,"variant":null,"day":"2028-02-29"})"));
  REQUIRE(free.has_value());
  CHECK_FALSE(free->routine_id.has_value());
  CHECK(free->variant_index == -1);
  CHECK(session::encode_session_data(*free) ==
        R"({"routine_id":null,"variant":null,"started_at_ms":0,"day":"2028-02-29"})");
}

TEST_CASE("session_record.session_needs_a_day") {
  check_invalid("session", without("session", "day"), session::decode_session);
  for (const char* day : {"\"2026-02-29\"", "\"2026-13-01\"", "\"2026-1-1\"", "\"2026-12-2x\"", "\"+026-12-21\"", "20261221",
                          "null"}) {
    check_invalid("session", std::string(R"({"day":)") + day + "}", session::decode_session);
  }
}

TEST_CASE("session_record.set_fields") {
  auto record = read_fixture("set");
  record.is_hidden = true;
  const auto set = session::decode_set(record);
  REQUIRE(set.has_value());
  CHECK(set->id == record.id);
  CHECK(set->session_id.to_hex() == "51000000000000000000000000000001");
  CHECK(set->exercise_id.to_hex() == "5c016a58ce1d999617508ed35b900bf6");
  CHECK(set->set_number == 1);
  CHECK(set->weight_g == 60000);
  CHECK(set->reps == 8);
  CHECK(set->logged_at_ms == 1797872520000);
  CHECK(set->is_hidden);
  CHECK(set->changed_at_ms == 1797872520000);
  CHECK(set->seq == 2);
}

TEST_CASE("session_record.set_needs_its_required_fields") {
  for (const char* key : {"session_id", "exercise_id", "weight_g", "reps", "logged_at_ms"}) {
    check_invalid("set", without("set", key), session::decode_set);
  }
  check_invalid("set", R"({"session_id":"xyz","exercise_id":"5c016a58ce1d999617508ed35b900bf6","weight_g":1,"reps":1,"logged_at_ms":1})",
                session::decode_set);
  for (const char* weight : {"1.5", "3000000000", "\"60\""}) {
    check_invalid("set",
                  std::string(R"({"session_id":"51000000000000000000000000000001",)"
                              R"("exercise_id":"5c016a58ce1d999617508ed35b900bf6","reps":1,"logged_at_ms":1,"weight_g":)") +
                      weight + "}",
                  session::decode_set);
  }
}

// The board has no field for these two keys of the web's (protocol/README.md): it must write them back.
TEST_CASE("session_record.keeps_rest") {
  const auto session = session::decode_session(read_fixture("session-rest"));
  REQUIRE(session.has_value());
  CHECK(has_same_value(session::encode_session_data(*session), read_fixture("session-rest").data, "rest"));
}

TEST_CASE("session_record.set_keeps_corrects") {
  const auto set = session::decode_set(read_fixture("set-corrects"));
  REQUIRE(set.has_value());
  CHECK(has_same_value(session::encode_set_data(*set), read_fixture("set-corrects").data, "corrects"));
}

TEST_CASE("session_record.seed_equipment") {
  const auto handles = session::make_seed_handles();
  REQUIRE(handles.size() == 1);
  CHECK(handles[0].name == "Dumbbell handle");
  CHECK(handles[0].weight_g == 1250);
  CHECK(handles[0].count == 2);
  CHECK(handles[0].is_default);
  const auto plates = session::make_seed_plates();
  REQUIRE(plates.size() == 2);
  CHECK(plates[0].weight_g == 2500);
  CHECK(plates[0].count == 4);
  CHECK(plates[1].weight_g == 500);
  CHECK(plates[1].count == 8);
}

// The rest end the web app or this device moved (protocol/README.md `session`): read, written back, and never dropped
// by a rewrite of the session.
TEST_CASE("session_record.rest") {
  const auto record = read_fixture("session-rest");
  const auto session = session::decode_session(record);
  REQUIRE(session.has_value());
  const session::RestEnd rest{journal::RecordId::parse_hex("5e000000000000000000000000000001").value(), 1797872610000};
  CHECK(session->rest == rest);
  CHECK(session->other_keys == "{}");
  journal::Record again = record;
  again.data = session::encode_session_data(*session);
  CHECK(has_same_value(record.data, again.data, "rest"));
  CHECK(session::decode_session(again).value() == *session);
  test_support::check_no_partial_encode([&] { return session::encode_session_data(*session); });

  CHECK_FALSE(session::decode_session(read_fixture("session"))->rest.has_value());
}

// A rest this firmware can't read is kept as any unknown key is.
TEST_CASE("session_record.rest_of_another_shape_is_kept") {
  const auto record = read_fixture("session");
  for (const char* rest : {R"("soon")", "null", R"({"set_id":"nope","ends_at_ms":1})",
                           R"({"set_id":"5e000000000000000000000000000001"})"}) {
    CAPTURE(rest);
    const std::string data = std::string(R"({"day":"2026-12-21","rest":)") + rest + "}";
    const auto session = session::decode_session(with_data(record, data));
    REQUIRE(session.has_value());
    CHECK_FALSE(session->rest.has_value());
    CHECK(has_same_value(data, session::encode_session_data(*session), "rest"));
  }
}

TEST_CASE("session_record.rest_change_round_trips") {
  test_support::check_round_trip(journal::RecordKind::rest_change, session::decode_rest_change,
                                 session::encode_rest_change_data);
  journal::Record record;
  record.id = journal::RecordId::parse_hex("c0000000000000000000000000000001").value();
  record.kind = journal::RecordKind::rest_change;
  record.changed_at_ms = 7;
  record.is_hidden = true;
  record.data = R"({"session_id":"51000000000000000000000000000001","set_id":"5e000000000000000000000000000001",)"
                R"("add_ms":60000})";
  const auto change = session::decode_rest_change(record);
  REQUIRE(change.has_value());
  CHECK(change->id == record.id);
  CHECK(change->set_id.to_hex() == "5e000000000000000000000000000001");
  CHECK(change->session_id.value().to_hex() == "51000000000000000000000000000001");
  CHECK(change->add_ms == 60'000);
  CHECK(change->is_hidden);
  CHECK(change->changed_at_ms == 7);
  // Without a set id or an add_ms: refused (the store counts it as ignored).
  record.data = R"({"session_id":"51000000000000000000000000000001","add_ms":60000})";
  CHECK_FALSE(session::decode_rest_change(record).has_value());
  record.data = R"({"session_id":"51000000000000000000000000000001","set_id":"5e000000000000000000000000000001"})";
  CHECK_FALSE(session::decode_rest_change(record).has_value());
}
