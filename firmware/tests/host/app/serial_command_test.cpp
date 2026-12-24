#include <doctest/doctest.h>

#include <string>

#include "app/model/serial_command.h"

using app::parse_serial_command;
using app::SerialCommandKind;

TEST_CASE("tap parses two numbers") {
  const auto command = parse_serial_command("tap 240 400", false);
  REQUIRE(command);
  CHECK(command->kind == SerialCommandKind::tap);
  CHECK(command->numbers[0] == 240);
  CHECK(command->numbers[1] == 400);
  CHECK(parse_serial_command("tap 240 240", false)->kind == SerialCommandKind::tap);
  CHECK_FALSE(parse_serial_command("tap 240", false));
  CHECK_FALSE(parse_serial_command("tap 240 400 5", false));
  CHECK_FALSE(parse_serial_command("tap 240 x", false));
  CHECK_FALSE(parse_serial_command("tap -1 400", false));
  CHECK(parse_serial_command("tap 240 400\r", false));  // a terminal's line end
}

TEST_CASE("drag parses five") {
  const auto command = parse_serial_command("drag 240 380 240 100 300", false);
  REQUIRE(command);
  CHECK(command->kind == SerialCommandKind::drag);
  CHECK(command->numbers == std::array<int32_t, 5>{240, 380, 240, 100, 300});
  CHECK_FALSE(parse_serial_command("drag 240 380 240 100", false));
  CHECK_FALSE(parse_serial_command("drag 240 380 240 100 99999", false));  // over kSerialDragMaxMs
}

TEST_CASE("wifi-join decodes hex") {
  const auto command = parse_serial_command("wifi-join 4d696e204e6174 6c c3a46e67 6f6f7264", false);
  CHECK_FALSE(command);  // three words after the command: not a join
  const auto join = parse_serial_command("wifi-join 4D696e204e6174 6c6f6e67206f6e65", false);
  REQUIRE(join);
  CHECK(join->kind == SerialCommandKind::wifi_join);
  CHECK(join->ssid == "Min Nat");
  CHECK(join->password == "long one");
  CHECK(join->text.empty());
  const auto open = parse_serial_command("wifi-join 476172", false);  // an open network: no password
  REQUIRE(open);
  CHECK(open->ssid == "Gar");
  CHECK(open->password.empty());
  CHECK_FALSE(parse_serial_command("wifi-join 4", false));     // odd length
  CHECK_FALSE(parse_serial_command("wifi-join zz00", false));  // not hex
  CHECK_FALSE(parse_serial_command("wifi-join", false));
}

TEST_CASE("type keeps spaces") {
  const auto command = parse_serial_command("type Tekniska  högskolan ", false);
  REQUIRE(command);
  CHECK(command->kind == SerialCommandKind::type);
  CHECK(command->text == "Tekniska  högskolan ");
  const auto tap_text = parse_serial_command("tap-text Continue", false);
  REQUIRE(tap_text);
  CHECK(tap_text->kind == SerialCommandKind::tap_text);
  CHECK(tap_text->text == "Continue");
  CHECK_FALSE(parse_serial_command("type", false));
  CHECK_FALSE(parse_serial_command("tap-text ", false));
}

TEST_CASE("test commands only in a test build") {
  for (const char* line : {"erase-user-data", "crash"}) {
    CAPTURE(line);
    CHECK_FALSE(parse_serial_command(line, false));
    CHECK(parse_serial_command(line, true));
  }
  CHECK(parse_serial_command("erase-user-data", true)->kind == SerialCommandKind::erase_user_data);
  CHECK_FALSE(parse_serial_command("erase-user-data now", true));
  // Every build: the plain ones.
  for (const char* line : {"memory", "log-dump"}) {
    CAPTURE(line);
    CHECK(parse_serial_command(line, false));
  }
  CHECK(parse_serial_command("log-dump", false)->kind == SerialCommandKind::log_dump);
  CHECK_FALSE(parse_serial_command("memory now", false));
}

TEST_CASE("the commute display's commands are unknown, in a test build too") {
  for (const char* line : {"sl-fail 9140 on", "seed-commute in 5", "seed-commute at 07:45", "seed-place-commute", "qr-url",
                           "refresh", "art-day 2027-12-13", "art-snapshots on", "clock-jump 2026-12-14 23:58",
                           "soak 5 10", "soak off"}) {
    CAPTURE(line);
    CHECK_FALSE(parse_serial_command(line, false));
    CHECK_FALSE(parse_serial_command(line, true));
  }
}

TEST_CASE("an overlong line is dropped") {
  const std::string text(app::kSerialLineMaxBytes - 9, 'a');
  CHECK(parse_serial_command("tap-text " + text, false));  // exactly the limit
  CHECK_FALSE(parse_serial_command("tap-text " + text + "a", false));
}

TEST_CASE("an unknown word is nullopt") {
  CHECK_FALSE(parse_serial_command("", false));
  CHECK_FALSE(parse_serial_command("tapp 1 2", false));
  CHECK_FALSE(parse_serial_command("TAP 1 2", false));
  CHECK(app::to_command_word(SerialCommandKind::tap_text) == "tap-text");
  CHECK(app::to_command_word(SerialCommandKind::erase_user_data) == "erase-user-data");
}
