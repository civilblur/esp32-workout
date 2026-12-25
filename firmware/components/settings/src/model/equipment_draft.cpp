// The equipment drafts: see settings/model/equipment_draft.h.
#include "settings/model/equipment_draft.h"

#include <algorithm>
#include <utility>

#include "session/model/session_record.h"

namespace settings {
namespace {

using session::Handle;
using session::WeightPlate;

constexpr int32_t kNewHandleWeightG = 1250;  // as the seed's handle
constexpr int32_t kNewHandleCount = 2;

bool is_heavier(const WeightPlate& a, const WeightPlate& b) { return a.weight_g > b.weight_g; }

template <class T>
const T* find_by_id(const std::vector<T>& values, const journal::RecordId& id) {
  const auto found = std::ranges::find(values, id, &T::id);
  return found == values.end() ? nullptr : &*found;
}

journal::Record to_record(const Handle& handle, journal::RecordTime now) {
  return journal::make_own_record(handle.id, journal::RecordKind::handle, now, handle.is_hidden,
                                  session::encode_handle_data(handle));
}

// The heaviest shown handle other than `id` (a tie: the first).
const Handle* find_heaviest_other(const history::TrainingState& state, const journal::RecordId& id) {
  const Handle* found = nullptr;
  for (const Handle& handle : state.handles) {
    if (handle.is_hidden || handle.id == id) continue;
    if (found == nullptr || handle.weight_g > found->weight_g) found = &handle;
  }
  return found;
}

}  // namespace

StepLimits get_plate_count_limits() { return {0, 40}; }
StepLimits get_plate_weight_limits() { return {kWeightStepG, 25'000}; }
StepLimits get_handle_weight_limits() { return {0, 10'000}; }
StepLimits get_handle_count_limits() { return {1, 10}; }

PlatesDraft start_plates(const history::TrainingState& state) {
  PlatesDraft draft;
  for (const WeightPlate& plate : state.plates) (plate.is_hidden ? draft.hidden : draft.plates).push_back(plate);
  std::ranges::stable_sort(draft.plates, is_heavier);
  return draft;
}

void set_plate_count(PlatesDraft& draft, size_t index, int32_t count) {
  if (index >= draft.plates.size()) return;
  const StepLimits limits = get_plate_count_limits();
  const int32_t clamped = std::clamp(count, limits.min, limits.max);
  if (clamped == draft.plates[index].count) return;
  draft.plates[index].count = clamped;
  draft.is_dirty = true;
}

void add_plate(PlatesDraft& draft, int32_t weight_g, const std::function<journal::RecordId()>& make_id) {
  const auto row = std::ranges::find(draft.plates, weight_g, &WeightPlate::weight_g);
  if (row != draft.plates.end()) {
    set_plate_count(draft, static_cast<size_t>(row - draft.plates.begin()), row->count + 1);
    return;
  }
  WeightPlate plate;
  const auto deleted = std::ranges::find(draft.hidden, weight_g, &WeightPlate::weight_g);
  if (deleted != draft.hidden.end()) {
    plate = *deleted;
    plate.is_hidden = false;
    draft.hidden.erase(deleted);
  } else {
    plate.id = make_id();
    plate.weight_g = weight_g;
  }
  plate.count = 1;
  draft.plates.insert(std::upper_bound(draft.plates.begin(), draft.plates.end(), plate, is_heavier), std::move(plate));
  draft.is_dirty = true;
}

std::vector<journal::Record> to_plate_records(const PlatesDraft& draft, const history::TrainingState& state,
                                             journal::RecordTime now) {
  std::vector<journal::Record> records;
  for (WeightPlate plate : draft.plates) {
    plate.is_hidden = plate.count == 0;
    const WeightPlate* kept = find_by_id(state.plates, plate.id);
    const bool is_same = kept != nullptr && kept->count == plate.count && kept->is_hidden == plate.is_hidden;
    if (kept == nullptr ? plate.is_hidden : is_same) continue;
    records.push_back(journal::make_own_record(plate.id, journal::RecordKind::weight_plate, now, plate.is_hidden,
                                               session::encode_weight_plate_data(plate)));
  }
  return records;
}

HandleDraft start_handle(const history::TrainingState& state, const journal::RecordId& id) {
  const Handle* kept = find_by_id(state.handles, id);
  HandleDraft draft;
  if (kept != nullptr) draft.handle = *kept;
  return draft;
}

HandleDraft start_new_handle(const history::TrainingState& state, const journal::RecordId& id) {
  HandleDraft draft;
  draft.is_new = true;
  draft.handle.id = id;
  draft.handle.weight_g = kNewHandleWeightG;
  draft.handle.count = kNewHandleCount;
  draft.handle.is_default = find_heaviest_other(state, id) == nullptr;
  return draft;
}

void set_handle_name(HandleDraft& draft, std::string name) {
  if (name == draft.handle.name) return;
  draft.handle.name = std::move(name);
  draft.is_dirty = true;
}

void step_handle_weight(HandleDraft& draft, int32_t steps) {
  const int32_t after = step_within(draft.handle.weight_g, steps * kWeightStepG, get_handle_weight_limits());
  draft.is_dirty = draft.is_dirty || after != draft.handle.weight_g;
  draft.handle.weight_g = after;
}

void step_handle_count(HandleDraft& draft, int32_t steps) {
  const int32_t after = step_within(draft.handle.count, steps, get_handle_count_limits());
  draft.is_dirty = draft.is_dirty || after != draft.handle.count;
  draft.handle.count = after;
}

void set_handle_default(HandleDraft& draft, bool is_default) {
  draft.is_dirty = draft.is_dirty || is_default != draft.handle.is_default;
  draft.handle.is_default = is_default;
}

void delete_handle(HandleDraft& draft) {
  draft.handle.is_hidden = true;
  draft.is_dirty = true;
}

std::vector<journal::Record> to_handle_records(const HandleDraft& draft, const history::TrainingState& state,
                                               journal::RecordTime now) {
  Handle handle = draft.handle;
  const Handle* kept = find_by_id(state.handles, handle.id);
  const bool was_default = kept != nullptr && kept->is_default;
  const bool takes_default = handle.is_default && !handle.is_hidden;

  // The handle the default goes to when this one gives it up.
  const Handle* heir = nullptr;
  if (!takes_default) {
    const bool has_another = std::ranges::any_of(state.handles, [&](const Handle& other) {
      return other.id != handle.id && !other.is_hidden && other.is_default;
    });
    if (was_default && !has_another) heir = find_heaviest_other(state, handle.id);
    // The only handle stays the default.
    if (!handle.is_hidden && find_heaviest_other(state, handle.id) == nullptr) handle.is_default = true;
  }

  std::vector<journal::Record> records;
  if (kept == nullptr || *kept != handle) records.push_back(to_record(handle, now));
  for (Handle other : state.handles) {
    if (other.id == handle.id || other.is_hidden) continue;
    const bool is_default = takes_default ? false : (heir != nullptr && other.id == heir->id) || other.is_default;
    if (is_default == other.is_default) continue;
    other.is_default = is_default;
    records.push_back(to_record(other, now));
  }
  return records;
}

}  // namespace settings
