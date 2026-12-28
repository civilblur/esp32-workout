#pragma once
// The SETTINGS tab's rules: the steppers' limits, the record a change writes and the theme kept on the device.
#include <cstdint>

#include "history/model/training_settings.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "shared/model/error.h"
#include "shared/port/kv_store.h"

namespace settings {

struct StepLimits {
  int32_t min;
  int32_t max;
};

StepLimits get_weekly_target_limits();  // 1 to 7
StepLimits get_remind_after_limits();   // 2 to 14 days
StepLimits get_heads_up_limits(int32_t remind_after);  // 0 (off) to remind after - 1

// `value` moved by delta, never past a limit; a value outside its limits only moves toward them.
int32_t step_within(int32_t value, int32_t delta, StepLimits limits);

enum class SettingKey { weekly_target, remind_after, heads_up, rest_alarm_stop };

// Alarm stops after's place in history::kRestAlarmStopValues (5 s, 10 s, 30 s, Never); a value not there is 10 s's.
int32_t get_rest_alarm_stop_index(int32_t stop_s);

// The settings with `key` moved by delta, never past a limit. A value stored outside its limits (the web's) only moves
// toward them. Lowering remind after lowers heads-up with it. Alarm stops after steps through its values, Never last.
history::TrainingSettings step_setting(history::TrainingSettings values, SettingKey key, int32_t delta);

// The `settings` record, under the id the settings were read with.
journal::Record to_settings_record(const history::TrainingSettings& values, journal::RecordTime now);

// GLOSSARY "Theme".
enum class Theme { dark, light };

Theme read_theme(const shared::KvStore& store);  // dark unless the store says "light"
shared::Result<void> write_theme(shared::KvStore& store, Theme theme);

}  // namespace settings
