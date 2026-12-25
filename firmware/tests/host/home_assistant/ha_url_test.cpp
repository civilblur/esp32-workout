// Copied from esp32-music-display tests/host/home_assistant/ha_url_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/ha_url.h"

#include <doctest/doctest.h>

TEST_CASE("make_ha_url adds scheme and port to a bare host") {
  CHECK(home_assistant::make_ha_url(" homeassistant.local ").value() == "http://homeassistant.local:8123");
  CHECK(home_assistant::make_ha_url("10.0.0.5").value() == "http://10.0.0.5:8123");
  CHECK(home_assistant::make_ha_url("10.0.0.5:8123").value() == "http://10.0.0.5:8123");
}

TEST_CASE("make_ha_url keeps explicit scheme and strips trailing slash") {
  CHECK(home_assistant::make_ha_url("https://ha.example.com/").value() == "https://ha.example.com");
  CHECK(home_assistant::make_ha_url("http://10.0.0.5:8123").value() == "http://10.0.0.5:8123");
}

TEST_CASE("make_ha_url rejects empty input and other schemes") {
  CHECK(home_assistant::make_ha_url("").error() == shared::Error::input_invalid);
  CHECK(home_assistant::make_ha_url("ftp://x").error() == shared::Error::input_invalid);
}

TEST_CASE("make_ha_url rejects a scheme without a host") {
  CHECK(home_assistant::make_ha_url("http://").error() == shared::Error::input_invalid);
  CHECK(home_assistant::make_ha_url("   ").error() == shared::Error::input_invalid);
}

TEST_CASE("to_ha_host keeps only the IP address or host name") {
  CHECK(home_assistant::to_ha_host("http://192.168.1.20:8123") == "192.168.1.20");
  CHECK(home_assistant::to_ha_host("https://user:secret@ha.example.com/lovelace") == "ha.example.com");
}

TEST_CASE("make_ws_url and make_resource_url") {
  CHECK(home_assistant::make_ws_url("https://ha.example.com") == "wss://ha.example.com/api/websocket");
  CHECK(home_assistant::make_resource_url("http://h:8123", "/api/media_player_proxy/media_player.k?token=t") ==
        "http://h:8123/api/media_player_proxy/media_player.k?token=t");
  CHECK(home_assistant::make_resource_url("http://h:8123", "https://i.scdn.co/a.jpg") == "https://i.scdn.co/a.jpg");
}

TEST_CASE("make_ws_url turns http into ws") {
  CHECK(home_assistant::make_ws_url("http://homeassistant.local:8123") ==
        "ws://homeassistant.local:8123/api/websocket");
}

TEST_CASE("make_discovered_url prefers internal_url") {
  CHECK(home_assistant::make_discovered_url({{"base_url", "http://a:8123"}, {"internal_url", "http://b:8123"}}) ==
        "http://b:8123");
  CHECK(home_assistant::make_discovered_url({{"base_url", "http://a:8123"}}) == "http://a:8123");
  CHECK_FALSE(home_assistant::make_discovered_url({}).has_value());
}
