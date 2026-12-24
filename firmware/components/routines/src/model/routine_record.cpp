#include "routines/model/routine_record.h"

#include <algorithm>
#include <optional>

#include "journal/model/record_data.h"

namespace routines {
namespace {

constexpr const char* kVariantBlock = "variant_block";

// A number of an item: the fallback when the key is absent or no number, nothing when it is no whole number in range.
std::optional<int32_t> parse_number(const cJSON* item, const char* key, int32_t fallback) {
  const cJSON* node = cJSON_GetObjectItemCaseSensitive(item, key);
  if (!cJSON_IsNumber(node)) return fallback;
  const auto value = journal::to_whole(*node);
  if (!value || *value < 0 || *value > 1'000'000) return std::nullopt;
  return static_cast<int32_t>(*value);
}

// Adds the item's entry to `entries`; one without an exercise is no entry. False for a number that is refused.
bool parse_entry(const cJSON* item, std::vector<RoutineEntry>& entries) {
  const auto hex = shared::get_json_string(item, "exercise_id");
  const auto id = hex ? journal::RecordId::parse_hex(*hex) : std::nullopt;
  if (!id) return true;
  RoutineEntry entry{.exercise_id = *id};
  const auto sets = parse_number(item, "sets", entry.sets);
  const auto reps = parse_number(item, "reps", entry.reps);
  const auto rest_s = parse_number(item, "rest_s", entry.rest_s);
  if (!sets || !reps || !rest_s) return false;
  entry.sets = *sets;
  entry.reps = *reps;
  entry.rest_s = *rest_s;
  entries.push_back(entry);
  return true;
}

// The builders give null when memory runs out, never a shorter list: DataWriter::add then refuses the whole record.
bool append(const shared::Json& list, shared::Json item) {
  if (!list || !item || !cJSON_AddItemToArray(list.get(), item.get())) return false;
  static_cast<void>(item.release());  // the list owns it now
  return true;
}

shared::Json make_entry(const RoutineEntry& entry) {
  shared::Json item{cJSON_CreateObject()};
  const bool is_complete = item &&
                           cJSON_AddStringToObject(item.get(), "exercise_id", entry.exercise_id.to_hex().c_str()) &&
                           cJSON_AddNumberToObject(item.get(), "sets", entry.sets) &&
                           cJSON_AddNumberToObject(item.get(), "reps", entry.reps) &&
                           cJSON_AddNumberToObject(item.get(), "rest_s", entry.rest_s);
  return is_complete ? std::move(item) : nullptr;
}

shared::Json make_block() {
  shared::Json item{cJSON_CreateObject()};
  return item && cJSON_AddTrueToObject(item.get(), kVariantBlock) ? std::move(item) : nullptr;
}

// The block is written only when there are variants to put in it.
shared::Json make_items(const Routine& routine) {
  shared::Json items{cJSON_CreateArray()};
  const auto size = static_cast<int32_t>(routine.entries.size());
  int32_t block_at = -1;
  if (!routine.variants.empty()) {
    block_at = routine.variant_position < 0 ? size : std::min(routine.variant_position, size);
  }
  for (int32_t i = 0; i <= size; ++i) {
    if (i == block_at && !append(items, make_block())) return nullptr;
    if (i < size && !append(items, make_entry(routine.entries[static_cast<size_t>(i)]))) return nullptr;
  }
  return items;
}

shared::Json make_variants(const Routine& routine) {
  shared::Json variants{cJSON_CreateArray()};
  for (const auto& entries : routine.variants) {
    shared::Json list{cJSON_CreateArray()};
    for (const RoutineEntry& entry : entries) {
      if (!append(list, make_entry(entry))) return nullptr;
    }
    if (!append(variants, std::move(list))) return nullptr;
  }
  return variants;
}

// The node when it is an array, else null (cJSON_ArrayForEach then runs no round).
const cJSON* as_array(const shared::Json& node) { return cJSON_IsArray(node.get()) ? node.get() : nullptr; }

}  // namespace

std::string encode_routine_data(const Routine& routine) {
  journal::DataWriter data;
  data.add_string("name", routine.name);
  data.add_string("short", routine.short_name);
  data.add_string("type", routine.type);
  data.add_string("note", routine.note);
  data.add("items", make_items(routine));
  data.add("variants", make_variants(routine));
  return data.finish(routine.other_keys);
}

shared::Result<Routine> decode_routine(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::routine);
  if (!data) return std::unexpected(data.error());

  Routine routine;
  routine.id = record.id;
  routine.is_hidden = record.is_hidden;
  routine.name = data->take_string("name").value_or("");
  routine.short_name = data->take_string("short").value_or("");
  routine.type = data->take_string("type").value_or("");
  routine.note = data->take_string("note").value_or("");

  bool is_valid = true;
  const auto variants = data->take("variants");
  const cJSON* list = nullptr;
  const cJSON* variants_array = as_array(variants);
  cJSON_ArrayForEach(list, variants_array) {
    std::vector<RoutineEntry>& entries = routine.variants.emplace_back();  // kept even if empty: variants are numbered
    const cJSON* item = nullptr;
    cJSON_ArrayForEach(item, list) {
      is_valid = parse_entry(item, entries) && is_valid;
    }
  }

  const auto items = data->take("items");
  const cJSON* item = nullptr;
  const cJSON* items_array = as_array(items);
  cJSON_ArrayForEach(item, items_array) {
    if (shared::get_json_bool(item, kVariantBlock).value_or(false)) {
      if (routine.variant_position < 0) routine.variant_position = static_cast<int32_t>(routine.entries.size());
    } else {
      is_valid = parse_entry(item, routine.entries) && is_valid;
    }
  }
  if (!is_valid) return std::unexpected(shared::Error::protocol_invalid);
  if (routine.variants.empty()) {
    routine.variant_position = -1;
  } else if (routine.variant_position < 0) {
    routine.variant_position = static_cast<int32_t>(routine.entries.size());
  }

  routine.other_keys = data->take_rest();
  return routine;
}

std::string encode_rotation_data(const Rotation& rotation) {
  shared::Json ids{cJSON_CreateArray()};
  for (const journal::RecordId& id : rotation.routine_ids) {
    if (!append(ids, shared::Json{cJSON_CreateString(id.to_hex().c_str())})) {
      ids.reset();
      break;
    }
  }
  journal::DataWriter data;
  data.add("routine_ids", std::move(ids));
  return data.finish(rotation.other_keys);
}

shared::Result<Rotation> decode_rotation(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::rotation);
  if (!data) return std::unexpected(data.error());

  Rotation rotation;
  rotation.id = record.id;
  const auto ids = data->take("routine_ids");
  const cJSON* item = nullptr;
  const cJSON* ids_array = as_array(ids);
  cJSON_ArrayForEach(item, ids_array) {
    const auto id = cJSON_IsString(item) ? journal::RecordId::parse_hex(item->valuestring) : std::nullopt;
    if (id) rotation.routine_ids.push_back(*id);
  }
  rotation.other_keys = data->take_rest();
  return rotation;
}

}  // namespace routines
