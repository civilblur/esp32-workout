#include "sync/model/server_address.h"

#include <doctest/doctest.h>

#include <string>

using server_sync::ServerAddress;
using server_sync::parse_server_address;

TEST_CASE("server_address.a_bare_host_gets_the_default_port") {
  const auto address = parse_server_address("192.168.8.178");
  REQUIRE(address.has_value());
  CHECK(*address == ServerAddress{"192.168.8.178", 8787});
  CHECK(server_sync::to_base_url(*address) == "http://192.168.8.178:8787");
  CHECK(server_sync::to_shown_text(*address) == "192.168.8.178:8787");
}

TEST_CASE("server_address.scheme_case_spaces_and_one_slash_are_accepted") {
  CHECK(parse_server_address(" http://NAS.local:8080/ ") == ServerAddress{"nas.local", 8080});
  CHECK(parse_server_address("HTTP://my-nas") == ServerAddress{"my-nas", 8787});
  CHECK(parse_server_address("nas:1") == ServerAddress{"nas", 1});
  CHECK(parse_server_address("nas:65535") == ServerAddress{"nas", 65535});
  CHECK(parse_server_address(std::string(253, 'a')).has_value());
}

TEST_CASE("server_address.everything_else_is_refused") {
  for (const char* typed : {"", "  ", "https://nas.local", "HTTPS://nas.local", "nas:0", "nas:65536", "nas:80a",
                            "nas:", "nas:-1", "nas:99999999999", ":80", "nas/path", "nas//", "http://", "user@nas",
                            "[::1]:8787", "na s", "nas:80:80"}) {
    CAPTURE(typed);
    CHECK_FALSE(parse_server_address(typed).has_value());
  }
  CHECK_FALSE(parse_server_address(std::string(254, 'a')).has_value());
}
