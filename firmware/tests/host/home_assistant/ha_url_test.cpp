// Copied from esp32-music-display tests/host/home_assistant/ha_url_test.cpp at a4cb6b61; changed: check_discovered_url cases added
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

TEST_CASE("check_discovered_url rebuilds scheme, host and port") {
  CHECK(home_assistant::check_discovered_url("http://192.168.1.20:8123") == "http://192.168.1.20:8123");
  CHECK(home_assistant::check_discovered_url("https://HA.Example.com:443/") == "https://ha.example.com:443");
  CHECK(home_assistant::check_discovered_url("http://homeassistant.local") == "http://homeassistant.local:80");
  CHECK(home_assistant::check_discovered_url("https://ha.example.com") == "https://ha.example.com:443");
  CHECK(home_assistant::check_discovered_url("http://[fd00::1]:8123") == "http://[fd00::1]:8123");
}

TEST_CASE("check_discovered_url refuses anything more than scheme, host and port") {
  for (const char* value : {
           "http://user@ha.local:8123", "http://user:secret@ha.local", "http://ha.local:8123@evil.example",
           "http://ha.local:8123\n", "http://ha\x1b[2J.local", "http://ha.local :8123", " http://ha.local",
           "http://ha.local\x7f", "http://h\xc3\xa4.local", "http://ha.local:8123/lovelace", "http://ha.local//",
           "http://ha.local:8123?token=t", "http://ha.local/?q", "http://ha.local:8123#x", "http://ha.local\\x",
           "http://ha%2elocal", "http://ha\"local", "ha.local:8123", "ftp://ha.local", "ws://ha.local",
           "http://", "http://:8123", "http://ha.local:", "http://ha.local:0", "http://ha.local:65536", ""}) {
    CAPTURE(value);
    CHECK_FALSE(home_assistant::check_discovered_url(value).has_value());
  }
}
