#include <doctest/doctest.h>

#include <string>

#include "sync/model/pairing_entry.h"

namespace {

using server_sync::PairingEntry;
using server_sync::PairingStep;

PairingEntry type(std::string_view digits, PairingEntry entry = {}) {
  for (const char digit : digits) entry = server_sync::press_digit(entry, digit);
  return entry;
}

}  // namespace

TEST_CASE("pairing_entry.digits_add_up_to_six") {
  CHECK(type("2", type("417")).digits == "4172");
  CHECK(type("1", type("123456")).digits == "123456");
  CHECK(type("123456").step == PairingStep::typing);
}

TEST_CASE("pairing_entry.a_digit_after_a_failure_starts_again") {
  for (const PairingStep step : {PairingStep::wrong, PairingStep::no_server, PairingStep::failed}) {
    const PairingEntry entry = server_sync::press_digit({"123456", step}, '3');
    CHECK(entry.digits == "3");
    CHECK(entry.step == PairingStep::typing);
  }
}

TEST_CASE("pairing_entry.delete") {
  CHECK(server_sync::press_delete(type("417")).digits == "41");
  CHECK(server_sync::press_delete({}).digits.empty());
  const PairingEntry after_wrong = server_sync::press_delete({"123456", PairingStep::wrong});
  CHECK(after_wrong.digits.empty());
  CHECK(after_wrong.step == PairingStep::typing);
  // The code was not judged: one digit off and it can be sent again.
  for (const PairingStep step : {PairingStep::no_server, PairingStep::failed}) {
    const PairingEntry entry = server_sync::press_delete({"123456", step});
    CHECK(entry.digits == "12345");
    CHECK(entry.step == PairingStep::typing);
  }
}

TEST_CASE("pairing_entry.pairing_ignores_the_pad") {
  const PairingEntry busy{"123456", PairingStep::pairing};
  CHECK(server_sync::press_digit(busy, '1').digits == "123456");
  CHECK(server_sync::press_digit(busy, '1').step == PairingStep::pairing);
  CHECK(server_sync::press_delete(busy).digits == "123456");
  CHECK(server_sync::press_delete(busy).step == PairingStep::pairing);
}

TEST_CASE("pairing_entry.ready_only_at_six_typed_digits") {
  CHECK_FALSE(server_sync::is_ready_to_pair(type("12345")));
  CHECK(server_sync::is_ready_to_pair(type("123456")));
  CHECK_FALSE(server_sync::is_ready_to_pair({"123456", PairingStep::pairing}));
  CHECK_FALSE(server_sync::is_ready_to_pair({"123456", PairingStep::wrong}));
}
