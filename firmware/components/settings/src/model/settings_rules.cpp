#include "settings/model/settings_rules.h"

#include <algorithm>
#include <string_view>

#include "shared/service/store_guard.h"

namespace settings {
namespace {

constexpr std::string_view kThemeKey = "theme";
constexpr std::string_view kDark = "dark";
constexpr std::string_view kLight = "light";

}  // namespace

int32_t step_within(int32_t value, int32_t delta, StepLimits limits) {
  if (delta > 0) return value >= limits.max ? value : std::min(value + delta, limits.max);
  if (delta < 0) return value <= limits.min ? value : std::max(value + delta, limits.min);
  return value;
}

StepLimits get_weekly_target_limits() { return {1, 7}; }
StepLimits get_remind_after_limits() { return {2, 14}; }
StepLimits get_heads_up_limits(int32_t remind_after) { return {0, std::max<int32_t>(remind_after - 1, 0)}; }

history::TrainingSettings step_setting(history::TrainingSettings values, SettingKey key, int32_t delta) {
  switch (key) {
    case SettingKey::weekly_target:
      values.weekly_target = step_within(values.weekly_target, delta, get_weekly_target_limits());
      break;
    case SettingKey::remind_after: {
      const int32_t before = values.remind_after_days;
      values.remind_after_days = step_within(before, delta, get_remind_after_limits());
      if (values.remind_after_days < before) {
        values.heads_up_days = std::min(values.heads_up_days, get_heads_up_limits(values.remind_after_days).max);
      }
      break;
    }
    case SettingKey::heads_up:
      values.heads_up_days =
          step_within(values.heads_up_days, delta, get_heads_up_limits(values.remind_after_days));
      break;
  }
  return values;
}

journal::Record to_settings_record(const history::TrainingSettings& values, journal::RecordTime now) {
  return journal::make_own_record(values.id, journal::RecordKind::settings, now, false,
                                  history::encode_settings_data(values));
}

Theme read_theme(const shared::KvStore& store) {
  const shared::Result<std::string> stored = store.read_string(kThemeKey);
  return stored && *stored == kLight ? Theme::light : Theme::dark;
}

shared::Result<void> write_theme(shared::KvStore& store, Theme theme) {
  bool is_read_only = false;  // a plain word: no version that could turn the store read-only
  return shared::write_if_changed(store, is_read_only, kThemeKey, theme == Theme::light ? kLight : kDark);
}

}  // namespace settings
