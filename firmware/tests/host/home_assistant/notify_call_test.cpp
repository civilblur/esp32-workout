// A notify action's call (home_assistant/model/notify_call.h): the one check that keeps the name out of the path's
// other parts, and the body; reminder::HaNotifier and RestAlarmSender both use them.
#include "home_assistant/model/notify_call.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>

TEST_CASE("notify_call: the service's name only when it is plain") {
  CHECK(home_assistant::get_notify_service(std::string("notify.mobile_app_phone")) == "mobile_app_phone");
  CHECK(home_assistant::get_notify_service(std::string("notify.notify")) == "notify");
  for (const std::optional<std::string>& action :
       {std::optional<std::string>{}, std::optional<std::string>{"notify."}, std::optional<std::string>{"script.x"},
        std::optional<std::string>{"notify.a/../b"}, std::optional<std::string>{"notify.a b"},
        std::optional<std::string>{"notify.Phone"}, std::optional<std::string>{"notify.a?b=c"}}) {
    CAPTURE(action.value_or("(none)"));
    CHECK(home_assistant::get_notify_service(action).empty());
  }
}

TEST_CASE("notify_call: the body holds the message, JSON-escaped") {
  CHECK(home_assistant::encode_notify_body("Train today") == R"({"message":"Train today"})");
  CHECK(home_assistant::encode_notify_body(R"(Say "hi")") == R"({"message":"Say \"hi\""})");
}
