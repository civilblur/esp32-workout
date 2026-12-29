#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "journal/model/record.h"
#include "shared/model/error.h"

namespace history {

// GLOSSARY "Alarm stops after": the values `rest_alarm_stop_s` may hold, in the stepper's order (0, Never, last).
inline constexpr std::array<int32_t, 4> kRestAlarmStopValues{5, 10, 30, 0};
inline constexpr int32_t kRestAlarmStopDefaultS = 10;
inline constexpr int32_t kRestAlarmStopNever = 0;  // until a tap

// GLOSSARY "Training settings": the `settings` record.
struct TrainingSettings {
  int32_t weekly_target = 2;
  int32_t remind_after_days = 3;
  int32_t heads_up_days = 1;
  int32_t session_gap_min = 120;
  int32_t rest_alarm_stop_s = kRestAlarmStopDefaultS;  // one of kRestAlarmStopValues; another reads 10
  // A whole number not among them (a later web's): written back as it was until this device changes the value, so a
  // write of another field doesn't turn the other side's choice into 10.
  std::optional<int32_t> unknown_rest_alarm_stop_s;
  std::string other_keys = "{}";
  // The record's id it was read with (the seed's `settings/main` until a newer record is applied): a write goes there.
  journal::RecordId id = {};

  bool operator==(const TrainingSettings&) const = default;
};

std::string encode_settings_data(const TrainingSettings& settings);
// GLOSSARY "Rest alarm": the record's `rest_alarm` as stored ("chime", "off", …; empty when absent or not a string).
// The web picks and writes it; the device only reads it (the Speaker rest alarm on Home Assistant plays it), so it
// stays in other_keys, written back as it was.
std::string get_rest_alarm(const TrainingSettings& settings);
// protocol_invalid for another kind, or without weekly_target.
shared::Result<TrainingSettings> decode_settings(const journal::Record& record);

TrainingSettings make_seed_settings();  // the seed's weekly target, the rest at these defaults

}  // namespace history
