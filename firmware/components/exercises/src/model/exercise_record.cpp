#include "exercises/model/exercise_record.h"

#include <algorithm>
#include <array>

#include "journal/model/record_data.h"

namespace exercises {
namespace {

constexpr std::array<std::string_view, 4> kEquipmentKeys{"dumbbell", "barbell", "bodyweight", "machine"};

std::optional<Equipment> parse_equipment_key(std::string_view key) {
  for (size_t i = 0; i < kEquipmentKeys.size(); ++i) {
    if (kEquipmentKeys[i] == key) return static_cast<Equipment>(i);
  }
  return std::nullopt;
}

// Absent: no groups. Anything else than a list of the 12 keys: nothing.
std::optional<std::vector<MuscleGroup>> parse_groups(const cJSON* list) {
  std::vector<MuscleGroup> groups;
  if (list == nullptr) return groups;
  if (!cJSON_IsArray(list)) return std::nullopt;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, list) {
    const auto group = cJSON_IsString(item) ? parse_group_key(item->valuestring) : std::nullopt;
    if (!group) return std::nullopt;
    groups.push_back(*group);
  }
  return groups;
}

shared::Json make_group_list(const std::vector<MuscleGroup>& groups) {
  shared::Json list{cJSON_CreateArray()};
  if (!list) return nullptr;
  for (const MuscleGroup group : groups) {
    shared::Json item{cJSON_CreateString(std::string(to_group_key(group)).c_str())};
    // Null when memory runs out, never a shorter list: DataWriter::add then refuses the whole record.
    if (!item || !cJSON_AddItemToArray(list.get(), item.get())) return nullptr;
    static_cast<void>(item.release());  // the list owns it now
  }
  return list;
}

}  // namespace

std::string encode_exercise_data(const Exercise& exercise) {
  journal::DataWriter data;
  data.add_string("name", exercise.name);
  data.add_text_or_null("short", exercise.short_name);
  data.add_string("primary", to_group_key(exercise.primary));
  data.add("secondary", make_group_list(exercise.secondary));
  data.add_string("equipment", kEquipmentKeys[static_cast<size_t>(exercise.equipment)]);
  data.add_int("dumbbells", exercise.dumbbell_count);
  data.add_int("weight_g", exercise.weight_g);
  data.add_int("sets", exercise.sets);
  data.add_int("reps", exercise.reps);
  data.add_int("rest_s", exercise.rest_s);
  data.add_string("note", exercise.note);
  data.add_string("how", exercise.how);
  data.add_text_or_null("picture", exercise.picture);
  data.add_id("handle_id", exercise.handle_id);
  return data.finish(exercise.other_keys);
}

shared::Result<Exercise> decode_exercise(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::exercise);
  if (!data) return std::unexpected(data.error());

  const auto name = data->take_string("name");
  const auto primary_key = data->take_string("primary");
  const auto primary = primary_key ? parse_group_key(*primary_key) : std::nullopt;
  const auto secondary = parse_groups(data->take("secondary").get());
  const auto equipment_key = data->take_string("equipment");
  const auto equipment = equipment_key ? parse_equipment_key(*equipment_key) : std::nullopt;
  if (!name || !primary || !secondary || !equipment) return std::unexpected(shared::Error::protocol_invalid);

  Exercise exercise;
  exercise.id = record.id;
  exercise.is_hidden = record.is_hidden;
  exercise.name = *name;
  exercise.short_name = data->take_string("short").value_or("");
  exercise.primary = *primary;
  exercise.secondary = *secondary;
  exercise.equipment = *equipment;
  const auto dumbbells = data->take_int("dumbbells");
  // Past the most (a wrong record) it takes the default, as a count that is no positive integer does.
  exercise.dumbbell_count = dumbbells && *dumbbells > 0 && *dumbbells <= kMaxDumbbellCount
                                ? *dumbbells
                                : get_default_dumbbell_count(*equipment);
  exercise.weight_g = data->take_int("weight_g").value_or(exercise.weight_g);
  exercise.sets = data->take_int("sets").value_or(exercise.sets);
  exercise.reps = data->take_int("reps").value_or(exercise.reps);
  exercise.rest_s = data->take_int("rest_s").value_or(exercise.rest_s);
  exercise.note = data->take_string("note").value_or("");
  exercise.how = data->take_string("how").value_or("");  // absent (a record from before it) or not text: none
  exercise.picture = data->take_string("picture").value_or("");
  exercise.handle_id = data->take_id("handle_id");
  exercise.other_keys = data->take_rest();
  return exercise;
}

}  // namespace exercises
