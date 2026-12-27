// Copied from esp32-music-display tests/host/home_assistant/ws_protocol_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/ws_protocol.h"

#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <vector>

#include "shared/model/json.h"

TEST_CASE("parse_ws_message reads result errors") {
  auto m = home_assistant::parse_ws_message(
               R"({"id":7,"type":"result","success":false,"error":{"code":"not_found","message":"x"}})")
               .value();
  CHECK(m.kind == home_assistant::WsKind::result);
  CHECK(m.id == 7);
  CHECK_FALSE(m.is_success);
  CHECK(m.error_code == "not_found");
}

TEST_CASE("parse_ws_message keeps the event body") {
  auto m = home_assistant::parse_ws_message(R"({"id":3,"type":"event","event":{"a":{}}})").value();
  CHECK(m.kind == home_assistant::WsKind::event);
  REQUIRE(m.event != nullptr);
  CHECK(shared::to_json_text(*m.event) == R"({"a":{}})");
}

TEST_CASE("parse_ws_message reads the auth phase and unknown types") {
  using home_assistant::WsKind;
  CHECK(home_assistant::parse_ws_message(R"({"type":"auth_required","ha_version":"2026.11"})")->kind ==
        WsKind::auth_required);
  CHECK(home_assistant::parse_ws_message(R"({"type":"auth_ok"})")->kind == WsKind::auth_ok);
  CHECK(home_assistant::parse_ws_message(R"({"type":"auth_invalid","message":"x"})")->kind == WsKind::auth_invalid);
  CHECK(home_assistant::parse_ws_message(R"({"id":4,"type":"pong"})")->kind == WsKind::pong);
  CHECK(home_assistant::parse_ws_message(R"({"type":"something_new"})")->kind == WsKind::other);
  auto ok = home_assistant::parse_ws_message(R"({"id":2,"type":"result","success":true,"result":null})").value();
  CHECK(ok.is_success);
  CHECK(ok.error_code.empty());
}

TEST_CASE("parse_ws_message rejects text without a type") {
  CHECK(home_assistant::parse_ws_message(R"({"id":1})").error() == shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_ws_message("{").error() == shared::Error::protocol_invalid);
}

TEST_CASE("encode_service_call targets the entity") {
  auto json =
      shared::parse_json(home_assistant::encode_service_call(9, {"media_player", "media_play_pause", "media_player.k"}))
          .value();
  CHECK(shared::get_json_string(json.get(), "type") == "call_service");
  CHECK(shared::get_json_number(json.get(), "id") == 9);
  CHECK(shared::get_json_string(cJSON_GetObjectItem(json.get(), "target"), "entity_id") == "media_player.k");
  CHECK(cJSON_GetObjectItem(json.get(), "service_data") == nullptr);
  auto set = shared::parse_json(home_assistant::encode_service_call(
                                    10, {"media_player", "volume_set", "media_player.k", "volume_level", 0.45}))
                 .value();
  CHECK(shared::get_json_number(cJSON_GetObjectItem(set.get(), "service_data"), "volume_level") == doctest::Approx(0.45));
}

TEST_CASE("encode_auth, encode_subscribe_entities, encode_unsubscribe and encode_ping") {
  CHECK(home_assistant::encode_auth("A") == R"({"type":"auth","access_token":"A"})");
  const std::vector<std::string_view> entity_ids{"media_player.k", "script.x"};
  CHECK(home_assistant::encode_subscribe_entities(1, entity_ids) ==
        R"({"id":1,"type":"subscribe_entities","entity_ids":["media_player.k","script.x"]})");
  CHECK(home_assistant::encode_unsubscribe(5, 1) == R"({"id":5,"type":"unsubscribe_events","subscription":1})");
  CHECK(home_assistant::encode_ping(6) == R"({"id":6,"type":"ping"})");
}
