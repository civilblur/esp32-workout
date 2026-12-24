// The equipment drafts: see settings/model/equipment_draft.h.
#include "settings/model/equipment_draft.h"

#include <algorithm>
#include <utility>

#include "session/model/session_record.h"

namespace settings {
namespace {

using session::Handle;
using session::WeightChip;

constexpr int32_t kNewHandleWeightG = 1250;  // as the seed's handle
constexpr int32_t kNewHandleCount = 2;

bool is_heavier(const WeightChip& a, const WeightChip& b) { return a.weight_g > b.weight_g; }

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

StepLimits get_chip_count_limits() { return {0, 40}; }
StepLimits get_chip_weight_limits() { return {kWeightStepG, 25'000}; }
StepLimits get_handle_weight_limits() { return {0, 10'000}; }
StepLimits get_handle_count_limits() { return {1, 10}; }

ChipsDraft start_chips(const history::TrainingState& state) {
  ChipsDraft draft;
  for (const WeightChip& chip : state.chips) (chip.is_hidden ? draft.hidden : draft.chips).push_back(chip);
  std::ranges::stable_sort(draft.chips, is_heavier);
  return draft;
}

void set_chip_count(ChipsDraft& draft, size_t index, int32_t count) {
  if (index >= draft.chips.size()) return;
  const StepLimits limits = get_chip_count_limits();
  const int32_t clamped = std::clamp(count, limits.min, limits.max);
  if (clamped == draft.chips[index].count) return;
  draft.chips[index].count = clamped;
  draft.is_dirty = true;
}

void add_chip(ChipsDraft& draft, int32_t weight_g, const std::function<journal::RecordId()>& make_id) {
  const auto row = std::ranges::find(draft.chips, weight_g, &WeightChip::weight_g);
  if (row != draft.chips.end()) {
    set_chip_count(draft, static_cast<size_t>(row - draft.chips.begin()), row->count + 1);
    return;
  }
  WeightChip chip;
  const auto deleted = std::ranges::find(draft.hidden, weight_g, &WeightChip::weight_g);
  if (deleted != draft.hidden.end()) {
    chip = *deleted;
    chip.is_hidden = false;
    draft.hidden.erase(deleted);
  } else {
    chip.id = make_id();
    chip.weight_g = weight_g;
  }
  chip.count = 1;
  draft.chips.insert(std::upper_bound(draft.chips.begin(), draft.chips.end(), chip, is_heavier), std::move(chip));
  draft.is_dirty = true;
}

std::vector<journal::Record> to_chip_records(const ChipsDraft& draft, const history::TrainingState& state,
                                             journal::RecordTime now) {
  std::vector<journal::Record> records;
  for (WeightChip chip : draft.chips) {
    chip.is_hidden = chip.count == 0;
    const WeightChip* kept = find_by_id(state.chips, chip.id);
    if (kept == nullptr ? chip.is_hidden : (kept->count == chip.count && kept->is_hidden == chip.is_hidden)) continue;
    records.push_back(journal::make_own_record(chip.id, journal::RecordKind::weight_chip, now, chip.is_hidden,
                                               session::encode_weight_chip_data(chip)));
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
