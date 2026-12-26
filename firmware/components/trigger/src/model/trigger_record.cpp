#include "trigger/model/trigger_record.h"

#include <algorithm>
#include <tuple>
#include <utility>

#include "journal/model/record_data.h"

namespace trigger {

shared::Result<TriggerButton> parse_trigger(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::trigger);
  if (!data) return std::unexpected(data.error());

  auto label = data->take_string("label");
  auto entity_id = data->take_string("entity_id");
  if (!label || !entity_id || entity_id->empty()) return std::unexpected(shared::Error::protocol_invalid);

  TriggerButton button;
  button.id = record.id;
  button.label = std::move(*label);
  button.entity_id = std::move(*entity_id);
  button.order = data->take_int("order").value_or(0);
  button.is_workout_music = data->take_bool("workout_music").value_or(false);
  button.other_keys = data->take_rest();
  return button;
}

std::string encode_trigger(const TriggerButton& button) {
  journal::DataWriter data;
  data.add_string("label", button.label);
  data.add_string("entity_id", button.entity_id);
  data.add_int("order", button.order);
  data.add_bool("workout_music", button.is_workout_music);
  return data.finish(button.other_keys);
}

std::vector<TriggerButton> make_trigger_list(const history::TrainingState& state) {
  std::vector<TriggerButton> buttons;
  for (const journal::Record& record : state.triggers) {
    if (record.is_hidden) continue;
    if (auto button = parse_trigger(record)) buttons.push_back(std::move(*button));
  }
  std::ranges::stable_sort(buttons, [](const TriggerButton& a, const TriggerButton& b) {
    return std::tie(a.order, a.label) < std::tie(b.order, b.label);
  });
  return buttons;
}

std::optional<TriggerButton> find_workout_music(const history::TrainingState& state) {
  std::optional<TriggerButton> music;
  const journal::Record* latest = nullptr;
  for (const journal::Record& record : state.triggers) {
    if (record.is_hidden || (latest != nullptr && !journal::is_newer(record, *latest))) continue;
    auto button = parse_trigger(record);
    if (!button || !button->is_workout_music) continue;
    music = std::move(*button);
    latest = &record;
  }
  return music;
}

}  // namespace trigger
