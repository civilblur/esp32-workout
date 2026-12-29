// The screen rotation in ScreenService (GLOSSARY "Screen rotation"; esp32-music-display's ScheduleService rotation, new
// cases here): read when the service is made, stored and turned at each write, never turned by start.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "display/model/display_settings.h"
#include "display/screen_test_support.h"
#include "shared/service/read_only_kv_store.h"

using screen_test::ScreenFixture;

namespace {

display::ScreenService make_service(ScreenFixture& f, shared::KvStore& store) {
  return {f.ha, store, f.clock, f.scheduler, [](float) {}, [] { return int64_t{0}; }, [] { return true; },
          [] { return 0; }};
}

}  // namespace

TEST_CASE("screen rotation is 0 with nothing stored, and start never turns the picture") {
  ScreenFixture f;
  std::vector<int32_t> turns;
  f.service.set_rotation = [&turns](int32_t rotation_deg) { turns.push_back(rotation_deg); };
  CHECK(f.service.get_rotation_deg() == 0);
  f.service.start();
  CHECK(turns.empty());
}

TEST_CASE("screen rotation is read from the store when the service is made; anything else reads as 0") {
  ScreenFixture f;
  MemoryKvStore store;
  REQUIRE(store.write_string("rotation_deg", "270"));
  CHECK(make_service(f, store).get_rotation_deg() == 270);
  REQUIRE(store.write_string("rotation_deg", "45"));
  CHECK(make_service(f, store).get_rotation_deg() == 0);
}

TEST_CASE("write_rotation_deg stores the rotation, turns the picture at once and logs it") {
  ScreenFixture f;
  std::vector<int32_t> turns;
  f.service.set_rotation = [&turns](int32_t rotation_deg) { turns.push_back(rotation_deg); };
  f.service.write_rotation_deg(90);
  CHECK(f.service.get_rotation_deg() == 90);
  CHECK(f.settings().read_setting(display::kScreenRotationSetting) == 90);
  CHECK(turns == std::vector<int32_t>{90});
  CHECK(f.lines == std::vector<std::string>{"screen: rotation 90"});
}

TEST_CASE("write_rotation_deg stores an unknown rotation as 0") {
  ScreenFixture f;
  f.service.write_rotation_deg(180);
  f.service.write_rotation_deg(45);
  CHECK(f.service.get_rotation_deg() == 0);
  CHECK(f.settings().read_setting(display::kScreenRotationSetting) == 0);
}

TEST_CASE("a rotation that can't be saved still turns the picture, and the log says so") {
  ScreenFixture f;
  MemoryKvStore store;
  shared::ReadOnlyKvStore read_only{store};  // a safe start's
  display::ScreenService service = make_service(f, read_only);
  std::vector<int32_t> turns;
  std::vector<std::string> lines;
  service.set_rotation = [&turns](int32_t rotation_deg) { turns.push_back(rotation_deg); };
  service.log = [&lines](std::string_view line) { lines.emplace_back(line); };
  service.write_rotation_deg(180);
  CHECK(turns == std::vector<int32_t>{180});
  CHECK(service.get_rotation_deg() == 180);
  CHECK(store.get_write_count() == 0);
  CHECK(lines == std::vector<std::string>{"screen: rotation not saved", "screen: rotation 180"});
}
