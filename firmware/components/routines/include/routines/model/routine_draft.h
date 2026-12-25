#pragma once
// The routine editor's draft (GLOSSARY "Draft"): every edit changes the draft alone; to_records gives what SAVE writes.
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "exercises/model/exercise.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"

namespace routines {

inline constexpr size_t kMaxRoutineNameBytes = 40;
inline constexpr int32_t kMinSets = 1;
inline constexpr int32_t kMaxSets = 10;
inline constexpr int32_t kMinReps = 1;
inline constexpr int32_t kMaxReps = 100;
inline constexpr int32_t kMaxRestS = 600;
inline constexpr int32_t kRestStepS = 15;

// block -1: the main list, which holds the variant block as one item when variant_position >= 0; block >= 0: that
// variant.
struct EntryRef {
  int32_t block = -1;
  int32_t index = 0;

  bool operator==(const EntryRef&) const = default;
};

struct RoutineDraft {
  Routine routine;
  std::vector<exercises::Exercise> exercises;  // copies of the exercises this draft changed or created
  bool is_new = false;
  bool is_dirty = false;
  bool is_deleted = false;
};

// The routine of `routine_id`, or a new one named `new_name` when there is none.
RoutineDraft start_draft(std::span<const Routine> routines, std::optional<journal::RecordId> routine_id,
                         std::string_view new_name, const std::function<journal::RecordId()>& make_id);

// An edit that changes something sets is_dirty. One that names no entry, block or exercise does nothing.
void rename(RoutineDraft& draft, std::string_view name);  // 1 to 40 bytes, else ignored
void add_entry(RoutineDraft& draft, int32_t block, const exercises::Exercise& exercise);
// Takes no exercise out of the draft: a new one removed here is still saved. The variant block is no entry.
void remove_entry(RoutineDraft& draft, EntryRef ref);
void move_item(RoutineDraft& draft, EntryRef ref, int32_t delta);    // stops at the ends
// A drag's drop (GLOSSARY "Drag handle"): the item at `from` takes the place of the item at `onto` in the same list,
// the ones between shift by one. Another list, the same place or one past an end does nothing.
void drop_item(RoutineDraft& draft, EntryRef from, EntryRef onto);
void set_sets(RoutineDraft& draft, EntryRef ref, int32_t sets);
void set_reps(RoutineDraft& draft, EntryRef ref, int32_t reps);
void set_rest(RoutineDraft& draft, EntryRef ref, int32_t rest_s);    // to the nearest step
void set_routine_type(RoutineDraft& draft, std::string_view key);            // a type key, or kept text
void add_variant(RoutineDraft& draft);                               // an empty one; SAVE drops it if it stays empty
void add_new_exercise(RoutineDraft& draft, int32_t block, std::string_view name,
                      const std::function<journal::RecordId()>& make_id);

// `current` holds the saved exercises; the draft's own copy goes before it.
void edit_exercise(RoutineDraft& draft, std::span<const exercises::Exercise> current, journal::RecordId id,
                   const std::function<void(exercises::Exercise&)>& edit);
// Hidden, and out of this draft's entries (E16). One the draft created is simply forgotten.
void hide_exercise(RoutineDraft& draft, std::span<const exercises::Exercise> current, journal::RecordId id);
void delete_routine(RoutineDraft& draft);

// The entry `ref` names; null for the variant block or past an end. Holds until the next edit.
const RoutineEntry* find_entry(const Routine& routine, EntryRef ref);
// Where the last entry of a block is (the one add_entry just made).
EntryRef get_last_entry(const Routine& routine, int32_t block);

// The draft's copy of an exercise, else the saved one; null when neither has it. Holds until the next edit.
const exercises::Exercise* find_draft_exercise(const RoutineDraft& draft, std::span<const exercises::Exercise> current,
                                               journal::RecordId id);

// Something changed, there is a name, and the main list or a variant has an entry. A deleted exercise needs no entry:
// its delete must reach SAVE.
bool can_save(const RoutineDraft& draft);

// What SAVE writes, in one append: the changed exercises, the routine, and after a delete the rotation without it.
// Nothing when nothing changed.
std::vector<journal::Record> to_records(const RoutineDraft& draft, std::span<const exercises::Exercise> current,
                                        const Rotation& rotation, journal::RecordTime now);

}  // namespace routines
