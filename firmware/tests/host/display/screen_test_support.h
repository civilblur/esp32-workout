#pragma once
// ScreenService for host tests (screen_service_test.cpp, screen_service_light_test.cpp): the service over
// FakeHaConnection (connected unless a test says otherwise), the fake KvStore, FakeClock and FakeScheduler; one helper
// moves the clock and the scheduler together; the presence sensor, the reference light and sun.sun report through
// their watches, as Home Assistant would.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "display/model/display_brightness.h"
#include "display/model/display_settings.h"
#include "display/model/ha_choices.h"
#include "display/service/screen_service.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"

namespace screen_test {

inline constexpr std::string_view kSensorId = "binary_sensor.office_presence";
inline constexpr std::string_view kLightId = "light.office";
inline constexpr std::string_view kSunId = "sun.sun";

struct ScreenFixture {
  FakeHaConnection ha;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  std::vector<float> backlight_pcts;
  std::vector<std::string> lines;
  int64_t touch_idle_ms = 0;
  std::optional<int32_t> local_minute = 12 * 60;  // nullopt: the clock not set
  display::ScreenService service{
      ha,
      store,
      clock,
      scheduler,
      [this](float backlight_pct) { backlight_pcts.push_back(backlight_pct); },
      [this] { return touch_idle_ms; },
      [this] { return local_minute.has_value(); },
      [this] { return local_minute.value_or(0); }};

  ScreenFixture() {
    ha.status = home_assistant::HaStatus::connected;
    service.log = [this](std::string_view line) { lines.emplace_back(line); };
  }

  // Time goes on by ms, the scheduler's jobs (the 1 s tick, the fades' steps) running as they come due.
  void advance_ms(int64_t ms) {
    constexpr int64_t kStepMs = 100;
    for (int64_t done = 0; done < ms; done += kStepMs) {
      const int64_t step = std::min(kStepMs, ms - done);
      clock.uptime_ms += step;
      scheduler.advance_ms(static_cast<uint32_t>(step));
    }
  }
  // As advance_ms, and nobody touches the screen meanwhile.
  void idle_ms(int64_t ms) {
    constexpr int64_t kStepMs = 100;
    for (int64_t done = 0; done < ms; done += kStepMs) {
      const int64_t step = std::min(kStepMs, ms - done);
      touch_idle_ms += step;
      clock.uptime_ms += step;
      scheduler.advance_ms(static_cast<uint32_t>(step));
    }
  }
  void touch() {
    touch_idle_ms = 0;
    service.refresh_backlight();
  }
  shared::SettingsStore settings() { return shared::SettingsStore{store}; }
  bool is_watched(std::string_view entity_id) const {
    const auto found = ha.watches.find(entity_id);
    return found != ha.watches.end() && found->second.count("display") == 1;
  }
};

inline home_assistant::EntityOption make_option(std::string_view entity_id, std::string_view name) {
  return home_assistant::EntityOption{
      .entity_id = std::pmr::string{entity_id}, .name = std::pmr::string{name}, .state = {}};
}

// The presence sensor's new state through its watch.
inline void report_presence(ScreenFixture& f, std::string_view state, bool is_resent = false) {
  home_assistant::EntityState entity{.entity_id = std::pmr::string{kSensorId},
                                     .state = std::pmr::string{state},
                                     .attributes = {},
                                     .is_resent = is_resent};
  f.ha.emit(entity);
}

// The light's new state (level 0 to 255, 0 = off) through its watch.
inline void report_light(ScreenFixture& f, int32_t brightness, bool is_resent = false) {
  home_assistant::EntityState entity{.entity_id = std::pmr::string{kLightId},
                                     .state = std::pmr::string{brightness > 0 ? "on" : "off"},
                                     .attributes = {},
                                     .is_resent = is_resent};
  entity.attributes.emplace("brightness", brightness > 0 ? std::to_string(brightness) : "");
  entity.attributes.emplace("supported_color_modes", "[\"brightness\"]");
  f.ha.emit(entity);
}

// The light without a value (unavailable, unknown).
inline void report_light_state(ScreenFixture& f, std::string_view state) {
  f.ha.emit({.entity_id = std::pmr::string{kLightId}, .state = std::pmr::string{state}, .attributes = {}});
}

inline void report_sun(ScreenFixture& f, std::string_view state) {
  f.ha.emit({.entity_id = std::pmr::string{kSunId}, .state = std::pmr::string{state}, .attributes = {}});
}

inline void start_with_presence_sensor(ScreenFixture& f) {
  f.service.start();
  f.service.set_watched({.presence = make_option(kSensorId, "Office presence"), .light = {}});
}

// The reference light, by night, Home Assistant connected; brightness 75, reference max 70, screen floor 10.
inline void start_with_light(ScreenFixture& f) {
  (void)f.settings().write_setting(display::kDisplayBrightnessSetting, 75);
  f.clock.uptime_ms = 1'000'000;
  f.touch_idle_ms = 100'000;
  f.service.start();
  f.service.set_watched({.presence = {}, .light = make_option(kLightId, "Office")});
  report_sun(f, "below_horizon");
}

// The follow fade to its end.
inline void finish_fade(ScreenFixture& f) {
  f.clock.uptime_ms += display::kFollowFadeMs;
  f.touch_idle_ms += display::kFollowFadeMs;
  f.scheduler.advance_ms(static_cast<uint32_t>(display::kFollowFadeMs));
}

}  // namespace screen_test
