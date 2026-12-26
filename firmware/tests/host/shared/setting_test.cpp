// Copied from esp32-music-display tests/host/shared/setting_test.cpp at 63816ace; changed: the memory store's header.
#include "shared/model/setting.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "fakes/memory_kv_store.h"

namespace look {

enum class Theme { dark, light };

std::string encode_setting_value(Theme value) { return value == Theme::light ? "light" : "dark"; }

shared::Result<Theme> parse_setting_value(std::string_view text, const shared::Setting<Theme>& /*setting*/) {
  if (text == "light" || text == "dark") {
    return text == "light" ? Theme::light : Theme::dark;
  }
  return std::unexpected(shared::Error::input_invalid);
}

}  // namespace look

TEST_CASE("settings store reads the default when missing or unreadable") {
  MemoryKvStore store;
  const shared::SettingsStore settings{store};
  CHECK(settings.read_setting(shared::Setting<bool>{"enabled", true}) == true);
  (void)store.write_string("off_minute", "x");
  CHECK(settings.read_setting(shared::Setting<int32_t>{"off_minute", 1380}) == 1380);
  CHECK(settings.read_schema_version() == 0);
}

TEST_CASE("settings store round-trips values and notifies") {
  MemoryKvStore store;
  shared::SettingsStore settings{store};
  std::vector<std::string> changed_keys;
  settings.on_setting_changed = [&](std::string_view key) { changed_keys.emplace_back(key); };
  const shared::Setting<int32_t> on_minute{"on_minute", 420};
  const shared::Setting<std::string> name{"name", ""};
  CHECK(settings.write_setting(on_minute, 60).has_value());
  CHECK(settings.write_setting(name, std::string{"Bedtime"}).has_value());
  CHECK(settings.read_setting(on_minute) == 60);
  CHECK(settings.read_setting(name) == "Bedtime");
  CHECK(changed_keys == std::vector<std::string>{"on_minute", "name"});
}

TEST_CASE("settings store keeps enums through their encode and parse overloads") {
  MemoryKvStore store;
  shared::SettingsStore settings{store};
  const shared::Setting<look::Theme> theme{"theme", look::Theme::dark};
  CHECK(settings.write_setting(theme, look::Theme::light).has_value());
  CHECK(store.read_string("theme").value() == "light");
  CHECK(settings.read_setting(theme) == look::Theme::light);
}
