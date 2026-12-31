#include "session/model/session_record.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <limits>
#include <optional>

#include "journal/model/record_data.h"

namespace session {
namespace {

// "YYYY-MM-DD", a date that exists.
std::optional<calendar::Date> parse_day_text(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return std::nullopt;
  bool is_digits = true;
  const auto read = [&](size_t from, size_t length) {
    int32_t number = 0;
    for (size_t i = from; i < from + length; ++i) {
      is_digits = is_digits && text[i] >= '0' && text[i] <= '9';
      number = number * 10 + (text[i] - '0');
    }
    return number;
  };
  const calendar::Date day{read(0, 4), read(5, 2), read(8, 2)};
  if (!is_digits || !calendar::is_valid(day)) return std::nullopt;
  return day;
}

std::string to_day_text(const calendar::Date& day) {
  const auto pad = [](int32_t number, size_t width) {
    std::string text = std::to_string(number);
    if (text.size() < width) text.insert(0, width - text.size(), '0');
    return text;
  };
  return pad(day.year, 4) + '-' + pad(day.month, 2) + '-' + pad(day.day, 2);
}

// The session's `rest`; none when it is absent or not of this shape (then it stays among the unknown keys).
std::optional<RestEnd> parse_rest(const std::string& data) {
  const auto json = shared::parse_json(data);
  if (!json) return std::nullopt;
  const cJSON* rest = cJSON_GetObjectItemCaseSensitive(json->get(), "rest");
  const cJSON* set_id = cJSON_GetObjectItemCaseSensitive(rest, "set_id");
  const cJSON* ends_at_ms = cJSON_GetObjectItemCaseSensitive(rest, "ends_at_ms");
  if (!cJSON_IsString(set_id) || ends_at_ms == nullptr) return std::nullopt;
  const auto id = journal::RecordId::parse_hex(set_id->valuestring);
  const auto end = journal::to_whole(*ends_at_ms);
  if (!id || !end) return std::nullopt;
  return RestEnd{*id, *end};
}

// Null when memory ran out, which DataWriter::add takes as a failed encode.
shared::Json make_rest(const RestEnd& rest) {
  shared::Json object{cJSON_CreateObject()};
  if (!object || !cJSON_AddStringToObject(object.get(), "set_id", rest.set_id.to_hex().c_str()) ||
      !cJSON_AddNumberToObject(object.get(), "ends_at_ms", static_cast<double>(rest.ends_at_ms))) {
    return nullptr;
  }
  return object;
}

}  // namespace

std::string encode_session_data(const Session& session) {
  journal::DataWriter data;
  data.add_id("routine_id", session.routine_id);
  if (session.variant_index < 0) {
    data.add("variant", shared::Json{cJSON_CreateNull()});
  } else {
    data.add_int("variant", int64_t{session.variant_index} + 1);
  }
  data.add_int("started_at_ms", session.started_at_ms);
  data.add_string("day", to_day_text(session.day));
  if (session.rest) data.add("rest", make_rest(*session.rest));
  return data.finish(session.other_keys);
}

shared::Result<Session> decode_session(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::session);
  if (!data) return std::unexpected(data.error());

  const auto day_text = data->take_string("day");
  const auto day = day_text ? parse_day_text(*day_text) : std::nullopt;
  if (!day) return std::unexpected(shared::Error::protocol_invalid);

  Session session;
  session.id = record.id;
  session.is_approximate = record.is_approx;
  session.is_hidden = record.is_hidden;
  session.changed_at_ms = record.changed_at_ms;
  session.day = *day;
  session.routine_id = data->take_id("routine_id");
  const auto variant = data->take_int("variant");
  session.variant_index = variant && *variant > 0 ? *variant - 1 : -1;
  session.started_at_ms = data->take_whole("started_at_ms").value_or(0);
  session.rest = parse_rest(record.data);
  if (session.rest) data->take("rest");
  session.other_keys = data->take_rest();
  return session;
}

std::string encode_rest_change_data(const RestChange& change) {
  journal::DataWriter data;
  if (change.session_id) data.add_string("session_id", change.session_id->to_hex());
  data.add_string("set_id", change.set_id.to_hex());
  data.add_int("add_ms", change.add_ms);
  return data.finish(change.other_keys);
}

shared::Result<RestChange> decode_rest_change(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::rest_change);
  if (!data) return std::unexpected(data.error());
  const auto session_id = data->take_id("session_id");
  const auto set_id = data->take_id("set_id");
  const auto add_ms = data->take_int("add_ms");
  // As on the server and the web: without a set or a whole `add_ms` it is none; a session is information only.
  if (!set_id || !add_ms) return std::unexpected(shared::Error::protocol_invalid);
  return RestChange{.id = record.id,
                    .session_id = session_id,
                    .set_id = *set_id,
                    .add_ms = *add_ms,
                    .is_hidden = record.is_hidden,
                    .changed_at_ms = record.changed_at_ms,
                    .other_keys = data->take_rest()};
}

std::string encode_set_data(const LoggedSet& set) {
  journal::DataWriter data;
  data.add_string("session_id", set.session_id.to_hex());
  data.add_string("exercise_id", set.exercise_id.to_hex());
  data.add_int("set_no", set.set_number);
  data.add_int("weight_g", set.weight_g);
  data.add_int("reps", set.reps);
  data.add_int("logged_at_ms", set.logged_at_ms);
  return data.finish(set.other_keys);
}

shared::Result<LoggedSet> decode_set(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::set);
  if (!data) return std::unexpected(data.error());

  const auto session_id = data->take_id("session_id");
  const auto exercise_id = data->take_id("exercise_id");
  const auto weight_g = data->take_int("weight_g");
  const auto reps = data->take_int("reps");
  const auto logged_at_ms = data->take_whole("logged_at_ms");
  if (!session_id || !exercise_id || !weight_g || !reps || !logged_at_ms) {
    return std::unexpected(shared::Error::protocol_invalid);
  }

  LoggedSet set;
  set.id = record.id;
  set.is_approximate = record.is_approx;
  set.is_hidden = record.is_hidden;
  set.changed_at_ms = record.changed_at_ms;
  set.seq = record.seq;
  set.session_id = *session_id;
  set.exercise_id = *exercise_id;
  set.set_number = data->take_int("set_no").value_or(set.set_number);
  set.weight_g = *weight_g;
  set.reps = *reps;
  set.logged_at_ms = *logged_at_ms;
  set.other_keys = data->take_rest();
  return set;
}

std::string encode_weight_plate_data(const WeightPlate& plate) {
  journal::DataWriter data;
  data.add_int("weight_g", plate.weight_g);
  data.add_int("count", plate.count);
  return data.finish(plate.other_keys);
}

shared::Result<WeightPlate> decode_weight_plate(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::weight_plate);
  if (!data) return std::unexpected(data.error());

  WeightPlate plate;
  plate.id = record.id;
  plate.is_hidden = record.is_hidden;
  // A weight no plate can be reads as 0, which the dumbbell view leaves out (never a real 100 kg plate); the count is held
  // to the most. The dumbbell view's tables grow with these.
  const int32_t weight_g = data->take_int("weight_g").value_or(0);
  plate.weight_g = weight_g >= 0 && weight_g <= kMaxPlateWeightG ? weight_g : 0;
  plate.count = std::clamp<int32_t>(data->take_int("count").value_or(0), 0, kMaxPlateCount);
  plate.other_keys = data->take_rest();
  return plate;
}

std::string encode_handle_data(const Handle& handle) {
  journal::DataWriter data;
  data.add_string("name", handle.name);
  data.add_int("weight_g", handle.weight_g);
  data.add_int("count", handle.count);
  data.add_bool("is_default", handle.is_default);
  return data.finish(handle.other_keys);
}

shared::Result<Handle> decode_handle(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::handle);
  if (!data) return std::unexpected(data.error());

  Handle handle;
  handle.id = record.id;
  handle.is_hidden = record.is_hidden;
  handle.name = data->take_string("name").value_or("");
  // A weight no handle can be makes it none you can load with (weight and count 0), never a real 100 kg handle.
  const int32_t weight_g = data->take_int("weight_g").value_or(0);
  const int32_t count = data->take_int("count").value_or(0);  // taken either way: no key is left for other_keys
  const bool is_weight_real = weight_g >= 0 && weight_g <= kMaxHandleWeightG;
  handle.weight_g = is_weight_real ? weight_g : 0;
  handle.count = is_weight_real ? std::clamp<int32_t>(count, 0, kMaxHandleCount) : 0;
  handle.is_default = data->take_bool("is_default").value_or(false);
  handle.other_keys = data->take_rest();
  return handle;
}

}  // namespace session
