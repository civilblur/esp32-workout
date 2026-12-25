#include "routines/model/routine_draft.h"

#include <algorithm>
#include <utility>

#include "exercises/model/exercise_record.h"
#include "routines/model/routine_record.h"

namespace routines {
namespace {

constexpr std::string_view kNewType = "full_body";
constexpr int32_t kNewExerciseWeightG = 8000;

const exercises::Exercise* find(std::span<const exercises::Exercise> exercises, const journal::RecordId& id) {
  const auto found = std::ranges::find(exercises, id, &exercises::Exercise::id);
  return found == exercises.end() ? nullptr : &*found;
}

// The entries of a block; null when `block` names none.
std::vector<RoutineEntry>* find_list(Routine& routine, int32_t block) {
  if (block == -1) return &routine.entries;
  if (block < 0 || static_cast<size_t>(block) >= routine.variants.size()) return nullptr;
  return &routine.variants[static_cast<size_t>(block)];
}

// The main list as it is shown: the entries, and nothing at the variant block's place.
std::vector<std::optional<RoutineEntry>> get_items(const Routine& routine) {
  std::vector<std::optional<RoutineEntry>> items(routine.entries.begin(), routine.entries.end());
  if (routine.variant_position >= 0) {
    const auto at = std::min(static_cast<size_t>(routine.variant_position), items.size());
    items.insert(items.begin() + static_cast<std::ptrdiff_t>(at), std::nullopt);
  }
  return items;
}

void set_items(Routine& routine, const std::vector<std::optional<RoutineEntry>>& items) {
  routine.entries.clear();
  routine.variant_position = -1;
  for (const auto& item : items) {
    if (item) {
      routine.entries.push_back(*item);
    } else {
      routine.variant_position = static_cast<int32_t>(routine.entries.size());
    }
  }
}

bool is_within(int32_t index, size_t size) { return index >= 0 && static_cast<size_t>(index) < size; }

// Where the entry `ref` names sits in its block's list; nothing for the variant block or past an end.
std::optional<int32_t> find_index(const Routine& routine, EntryRef ref) {
  if (ref.block != -1) {
    if (!is_within(ref.block, routine.variants.size())) return std::nullopt;
    if (!is_within(ref.index, routine.variants[static_cast<size_t>(ref.block)].size())) return std::nullopt;
    return ref.index;
  }
  const auto items = get_items(routine);
  if (!is_within(ref.index, items.size()) || !items[static_cast<size_t>(ref.index)]) return std::nullopt;
  const bool is_behind_block = routine.variant_position >= 0 && ref.index > routine.variant_position;
  return ref.index - (is_behind_block ? 1 : 0);
}

void set_number(RoutineDraft& draft, EntryRef ref, int32_t RoutineEntry::* number, int32_t value) {
  const auto index = find_index(draft.routine, ref);
  if (!index) return;
  int32_t& kept = (*find_list(draft.routine, ref.block))[static_cast<size_t>(*index)].*number;
  if (kept == value) return;
  kept = value;
  draft.is_dirty = true;
}

// Takes the entry at `index` out of the main list; the block stays between the same neighbours.
void erase_main(Routine& routine, int32_t index) {
  routine.entries.erase(routine.entries.begin() + index);
  if (index < routine.variant_position) --routine.variant_position;
}

void keep_exercise(RoutineDraft& draft, exercises::Exercise exercise) {
  const auto found = std::ranges::find(draft.exercises, exercise.id, &exercises::Exercise::id);
  if (found == draft.exercises.end()) {
    draft.exercises.push_back(std::move(exercise));
  } else {
    *found = std::move(exercise);
  }
  draft.is_dirty = true;
}

journal::Record make_routine_record(const Routine& routine, journal::RecordTime now) {
  return journal::make_own_record(routine.id, journal::RecordKind::routine, now, routine.is_hidden,
                                  encode_routine_data(routine));
}

}  // namespace

RoutineDraft start_draft(std::span<const Routine> routines, std::optional<journal::RecordId> routine_id,
                         std::string_view new_name, const std::function<journal::RecordId()>& make_id) {
  RoutineDraft draft;
  if (routine_id) {
    const auto found = std::ranges::find(routines, *routine_id, &Routine::id);
    if (found != routines.end()) {
      draft.routine = *found;
      return draft;
    }
  }
  draft.is_new = true;
  draft.routine.id = make_id();
  draft.routine.name = new_name;
  draft.routine.short_name = exercises::make_short_name(new_name);
  draft.routine.type = kNewType;
  return draft;
}

void rename(RoutineDraft& draft, std::string_view name) {
  if (name.empty() || name.size() > kMaxRoutineNameBytes || name == draft.routine.name) return;
  draft.routine.name = name;
  if (draft.is_new) draft.routine.short_name = exercises::make_short_name(name);
  draft.is_dirty = true;
}

void add_entry(RoutineDraft& draft, int32_t block, const exercises::Exercise& exercise) {
  std::vector<RoutineEntry>* list = find_list(draft.routine, block);
  if (list == nullptr) return;
  list->push_back({.exercise_id = exercise.id,
                   .sets = std::clamp(exercise.sets, kMinSets, kMaxSets),
                   .reps = std::clamp(exercise.reps, kMinReps, kMaxReps),
                   .rest_s = std::clamp(exercise.rest_s, int32_t{0}, kMaxRestS)});
  draft.is_dirty = true;
}

void remove_entry(RoutineDraft& draft, EntryRef ref) {
  const auto index = find_index(draft.routine, ref);
  if (!index) return;
  if (ref.block == -1) {
    erase_main(draft.routine, *index);
  } else {
    std::vector<RoutineEntry>& list = *find_list(draft.routine, ref.block);
    list.erase(list.begin() + *index);
  }
  draft.is_dirty = true;
}

void move_item(RoutineDraft& draft, EntryRef ref, int32_t delta) {
  // The main list moves with the block in it, so the block is an item like any other.
  auto items = ref.block == -1 ? get_items(draft.routine) : std::vector<std::optional<RoutineEntry>>{};
  if (ref.block != -1) {
    const std::vector<RoutineEntry>* list = find_list(draft.routine, ref.block);
    if (list == nullptr) return;
    items.assign(list->begin(), list->end());
  }
  if (!is_within(ref.index, items.size())) return;
  const auto last = static_cast<int64_t>(items.size()) - 1;
  const auto to = static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(ref.index) + delta, 0, last));
  if (to == ref.index) return;

  const auto item = items[static_cast<size_t>(ref.index)];
  items.erase(items.begin() + ref.index);
  items.insert(items.begin() + to, item);
  if (ref.block == -1) {
    set_items(draft.routine, items);
  } else {
    std::vector<RoutineEntry>& list = *find_list(draft.routine, ref.block);
    list.clear();
    for (const auto& entry : items) list.push_back(*entry);
  }
  draft.is_dirty = true;
}

void drop_item(RoutineDraft& draft, EntryRef from, EntryRef onto) {
  if (from.block != onto.block) return;
  size_t count = 0;
  if (from.block == -1) {
    count = get_items(draft.routine).size();
  } else if (const std::vector<RoutineEntry>* list = find_list(draft.routine, from.block)) {
    count = list->size();
  }
  if (!is_within(onto.index, count)) return;  // move_item checks `from`
  move_item(draft, from, onto.index - from.index);
}

void set_sets(RoutineDraft& draft, EntryRef ref, int32_t sets) {
  set_number(draft, ref, &RoutineEntry::sets, std::clamp(sets, kMinSets, kMaxSets));
}

void set_reps(RoutineDraft& draft, EntryRef ref, int32_t reps) {
  set_number(draft, ref, &RoutineEntry::reps, std::clamp(reps, kMinReps, kMaxReps));
}

void set_rest(RoutineDraft& draft, EntryRef ref, int32_t rest_s) {
  const int32_t bounded = std::clamp(rest_s, int32_t{0}, kMaxRestS);
  set_number(draft, ref, &RoutineEntry::rest_s, (bounded + kRestStepS / 2) / kRestStepS * kRestStepS);
}

void set_routine_type(RoutineDraft& draft, std::string_view key) {
  if (key == draft.routine.type) return;
  draft.routine.type = key;
  draft.is_dirty = true;
}

void add_variant(RoutineDraft& draft) {
  draft.routine.variants.emplace_back();
  if (draft.routine.variant_position < 0) {
    draft.routine.variant_position = static_cast<int32_t>(draft.routine.entries.size());
  }
  draft.is_dirty = true;
}

void add_new_exercise(RoutineDraft& draft, int32_t block, std::string_view name,
                      const std::function<journal::RecordId()>& make_id) {
  if (find_list(draft.routine, block) == nullptr) return;
  exercises::Exercise exercise;  // its defaults: dumbbell, chest, 3 x 10, 90 s, no picture
  exercise.id = make_id();
  exercise.name = name;
  exercise.short_name = exercises::make_short_name(name);  // E13's default
  exercise.weight_g = kNewExerciseWeightG;
  add_entry(draft, block, exercise);
  keep_exercise(draft, std::move(exercise));
}

const RoutineEntry* find_entry(const Routine& routine, EntryRef ref) {
  const auto index = find_index(routine, ref);
  if (!index) return nullptr;
  const auto& list = ref.block == -1 ? routine.entries : routine.variants[static_cast<size_t>(ref.block)];
  return &list[static_cast<size_t>(*index)];
}

EntryRef get_last_entry(const Routine& routine, int32_t block) {
  if (block != -1) return {block, static_cast<int32_t>(routine.variants[static_cast<size_t>(block)].size()) - 1};
  const auto last = static_cast<int32_t>(routine.entries.size()) - 1;
  const bool is_behind_block = routine.variant_position >= 0 && routine.variant_position <= last;
  return {-1, last + (is_behind_block ? 1 : 0)};
}

const exercises::Exercise* find_draft_exercise(const RoutineDraft& draft, std::span<const exercises::Exercise> current,
                                               journal::RecordId id) {
  const exercises::Exercise* own = find(draft.exercises, id);
  return own != nullptr ? own : find(current, id);
}

void edit_exercise(RoutineDraft& draft, std::span<const exercises::Exercise> current, journal::RecordId id,
                   const std::function<void(exercises::Exercise&)>& edit) {
  const exercises::Exercise* found = find_draft_exercise(draft, current, id);
  if (found == nullptr) return;
  exercises::Exercise exercise = *found;
  edit(exercise);
  exercise.id = id;
  std::erase(exercise.secondary, exercise.primary);
  if (exercise == *found) return;
  keep_exercise(draft, std::move(exercise));
}

void hide_exercise(RoutineDraft& draft, std::span<const exercises::Exercise> current, journal::RecordId id) {
  if (find(current, id) != nullptr) {
    edit_exercise(draft, current, id, [](exercises::Exercise& exercise) { exercise.is_hidden = true; });
  } else if (std::erase_if(draft.exercises, [&id](const exercises::Exercise& exercise) { return exercise.id == id; }) ==
             0) {
    return;
  }
  const auto is_it = [&id](const RoutineEntry& entry) { return entry.exercise_id == id; };
  for (auto i = static_cast<int32_t>(draft.routine.entries.size()) - 1; i >= 0; --i) {
    if (is_it(draft.routine.entries[static_cast<size_t>(i)])) erase_main(draft.routine, i);
  }
  for (auto& variant : draft.routine.variants) std::erase_if(variant, is_it);
  draft.is_dirty = true;
}

void delete_routine(RoutineDraft& draft) {
  draft.is_deleted = true;
  draft.routine.is_hidden = true;
  draft.is_dirty = true;
}

bool can_save(const RoutineDraft& draft) {
  const Routine& routine = draft.routine;
  const bool has_entry =
      !routine.entries.empty() || std::ranges::any_of(routine.variants, [](const auto& list) { return !list.empty(); });
  const bool hides_an_exercise = std::ranges::any_of(draft.exercises, &exercises::Exercise::is_hidden);
  return draft.is_dirty && !routine.name.empty() && (has_entry || hides_an_exercise);
}

std::vector<journal::Record> to_records(const RoutineDraft& draft, std::span<const exercises::Exercise> current,
                                        const Rotation& rotation, journal::RecordTime now) {
  std::vector<journal::Record> records;
  if (!draft.is_dirty) return records;

  // The exercises first: whatever of the append is read back, a routine never names one that is not there yet.
  for (const exercises::Exercise& exercise : draft.exercises) {
    const exercises::Exercise* saved = find(current, exercise.id);
    if (saved != nullptr && *saved == exercise) continue;
    records.push_back(journal::make_own_record(exercise.id, journal::RecordKind::exercise, now, exercise.is_hidden,
                                               exercises::encode_exercise_data(exercise)));
  }
  if (draft.is_new && draft.is_deleted) return records;

  Routine routine = draft.routine;
  std::erase_if(routine.variants, [](const auto& list) { return list.empty(); });
  if (routine.variants.empty()) routine.variant_position = -1;
  records.push_back(make_routine_record(routine, now));

  if (draft.is_deleted) {
    Rotation without = rotation;
    if (std::erase(without.routine_ids, routine.id) > 0) {
      records.push_back(journal::make_own_record(without.id, journal::RecordKind::rotation, now, false,
                                                 encode_rotation_data(without)));
    }
  }
  return records;
}

}  // namespace routines
