#pragma once
// The owner's weight chips and handles while they are edited, and the records a save writes (GLOSSARY "Weight chip",
// "Handle").
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "session/model/equipment.h"
#include "settings/model/settings_rules.h"

namespace settings {

inline constexpr int32_t kWeightStepG = 250;
inline constexpr size_t kHandleNameMaxBytes = 30;

StepLimits get_chip_count_limits();     // 0 to 40
StepLimits get_chip_weight_limits();    // of a new chip: 0.25 to 25 kg
StepLimits get_handle_weight_limits();  // 0 to 10 kg
StepLimits get_handle_count_limits();   // 1 to 10

struct ChipsDraft {
  std::vector<session::WeightChip> chips;  // the rows, heaviest first
  bool is_dirty = false;
  // Deleted chips: adding their weight again brings the same record back (the Contract has one record per weight).
  std::vector<session::WeightChip> hidden = {};
};

ChipsDraft start_chips(const history::TrainingState& state);
void set_chip_count(ChipsDraft& draft, size_t index, int32_t count);
// One more chip of this weight: on its row, or a new row with one.
void add_chip(ChipsDraft& draft, int32_t weight_g, const std::function<journal::RecordId()>& make_id);
// The changed chips only; a count of 0 is saved hidden.
std::vector<journal::Record> to_chip_records(const ChipsDraft& draft, const history::TrainingState& state,
                                             journal::RecordTime now);

struct HandleDraft {
  session::Handle handle;
  bool is_new = false;
  bool is_dirty = false;
};

HandleDraft start_handle(const history::TrainingState& state, const journal::RecordId& id);  // one that is there
HandleDraft start_new_handle(const history::TrainingState& state, const journal::RecordId& id);
void set_handle_name(HandleDraft& draft, std::string name);
void step_handle_weight(HandleDraft& draft, int32_t steps);  // of 0.25 kg
void step_handle_count(HandleDraft& draft, int32_t steps);
void set_handle_default(HandleDraft& draft, bool is_default);
void delete_handle(HandleDraft& draft);
// The handle and every other one whose default changes with it: there is one default while there is a handle.
std::vector<journal::Record> to_handle_records(const HandleDraft& draft, const history::TrainingState& state,
                                               journal::RecordTime now);

}  // namespace settings
