#include "history/model/training_settings.h"

#include <algorithm>
#include <utility>

#include "journal/model/record_data.h"
#include "journal/model/seed_records.h"
#include "shared/model/json.h"

namespace history {

int64_t get_session_gap_ms(const TrainingSettings& settings) {
  constexpr int32_t kDefaultGapMin = 120;
  return int64_t{settings.session_gap_min > 0 ? settings.session_gap_min : kDefaultGapMin} * 60'000;
}

std::string encode_settings_data(const TrainingSettings& settings) {
  journal::DataWriter data;
  data.add_int("weekly_target", settings.weekly_target);
  data.add_int("remind_after_days", settings.remind_after_days);
  data.add_int("heads_up_days", settings.heads_up_days);
  data.add_int("session_gap_min", settings.session_gap_min);
  data.add_int("rest_alarm_stop_s", settings.unknown_rest_alarm_stop_s.value_or(settings.rest_alarm_stop_s));
  return data.finish(settings.other_keys);
}

std::string get_rest_alarm(const TrainingSettings& settings) {
  const auto root = shared::parse_json(settings.other_keys);
  if (!root) return {};
  return shared::get_json_string(root->get(), "rest_alarm").value_or(std::string());
}

shared::Result<TrainingSettings> decode_settings(const journal::Record& record) {
  auto data = journal::DataReader::open(record, journal::RecordKind::settings);
  if (!data) return std::unexpected(data.error());

  const auto weekly_target = data->take_int("weekly_target");
  if (!weekly_target) return std::unexpected(shared::Error::protocol_invalid);

  TrainingSettings settings;
  settings.id = record.id;
  settings.weekly_target = *weekly_target > 0 ? *weekly_target : settings.weekly_target;  // as the server
  settings.remind_after_days = data->take_int("remind_after_days").value_or(settings.remind_after_days);
  settings.heads_up_days = data->take_int("heads_up_days").value_or(settings.heads_up_days);
  settings.session_gap_min = data->take_int("session_gap_min").value_or(settings.session_gap_min);
  const auto stop_s = data->take_int("rest_alarm_stop_s");
  if (stop_s && std::ranges::find(kRestAlarmStopValues, *stop_s) != kRestAlarmStopValues.end()) {
    settings.rest_alarm_stop_s = *stop_s;
  } else if (stop_s) {
    settings.unknown_rest_alarm_stop_s = *stop_s;  // reads 10, written back as it was
  }
  settings.other_keys = data->take_rest();
  return settings;
}

TrainingSettings make_seed_settings() {
  auto seeds = journal::decode_seed_records(journal::RecordKind::settings, decode_settings);
  return seeds.empty() ? TrainingSettings{} : std::move(seeds.front());
}

}  // namespace history
