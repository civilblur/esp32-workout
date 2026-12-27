// Copied from esp32-music-display tests/host/shared/outgoing_allowlist_test.cpp at a4cb6b61; changed: no time servers or is_ipv4_address; the gate is a class with a log member
#include <doctest/doctest.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/outgoing_allowlist.h"
#include "shared/service/outgoing_gate.h"

using shared::OutgoingDestination;

TEST_CASE("make_outgoing_destination reads the host and port of a url or host:port") {
  CHECK(shared::make_outgoing_destination("http://192.168.1.20:8123/api/states?x=1") ==
        OutgoingDestination{"192.168.1.20", 8123});
  CHECK(shared::make_outgoing_destination("https://Tasks.Example.org./dav/") ==
        OutgoingDestination{"tasks.example.org", 443});
  CHECK(shared::make_outgoing_destination("ws://ha.local/api/websocket") == OutgoingDestination{"ha.local", 80});
  CHECK(shared::make_outgoing_destination("https://anna:secret@h.example:8443/x") ==
        OutgoingDestination{"h.example", 8443});
  CHECK(shared::make_outgoing_destination("http://[fd00::1]:8123/") == OutgoingDestination{"fd00::1", 8123});
  CHECK(shared::make_outgoing_destination("10.0.0.5:32500") == OutgoingDestination{"10.0.0.5", 32500});
  CHECK(shared::make_outgoing_destination("ntp.netnod.se", 123) == OutgoingDestination{"ntp.netnod.se", 123});
  CHECK(shared::make_outgoing_destination("ntp.netnod.se").error() == shared::Error::input_invalid);  // no port
  CHECK(shared::make_outgoing_destination("ftp://h.example/").error() == shared::Error::input_invalid);
  CHECK(shared::make_outgoing_destination("http://h.example:0/").error() == shared::Error::input_invalid);
  CHECK(shared::make_outgoing_destination("http://h.example:99999/").error() == shared::Error::input_invalid);
  CHECK(shared::make_outgoing_destination("http:///path").error() == shared::Error::input_invalid);
}

TEST_CASE("the allowlist holds the owner's addresses, and nothing else") {
  const std::array<std::string, 4> addresses = {"http://192.168.1.20:8123", "https://tasks.example.org/dav/",
                                                "10.0.0.5:32500", ""};
  const shared::OutgoingAllowlist allowlist = shared::make_outgoing_allowlist(addresses);
  CHECK(allowlist.destinations.size() == 3);
  CHECK(shared::is_destination_allowed(allowlist, {"192.168.1.20", 8123}));
  CHECK(shared::is_destination_allowed(allowlist, {"tasks.example.org", 443}));
  CHECK(shared::is_destination_allowed(allowlist, {"10.0.0.5", 32500}));
  CHECK_FALSE(shared::is_destination_allowed(allowlist, {"192.168.1.20", 80}));  // the right host, another port
  CHECK_FALSE(shared::is_destination_allowed(allowlist, {"evil.example", 443}));
  CHECK(shared::to_outgoing_refused_text({"evil.example", 443}) ==
        "outgoing refused: evil.example:443 (not set by the owner)");
  CHECK(shared::to_destination_text({"fd00::1", 8123}) == "[fd00::1]:8123");
}

TEST_CASE("the gate reads the allowlist anew: a changed address replaces the old one") {
  std::string server_url = "https://old.example/dav/";
  std::vector<std::string> log_lines;
  shared::OutgoingGate gate{[&server_url] {
    const std::array<std::string, 1> addresses = {server_url};
    return shared::make_outgoing_allowlist(addresses);
  }};
  gate.log = [&log_lines](std::string_view line) { log_lines.emplace_back(line); };
  CHECK(gate.is_outgoing_allowed("https://old.example/dav/projects/1/a.ics"));
  CHECK_FALSE(gate.is_outgoing_allowed("https://other.example/dav/?token=t"));
  CHECK_FALSE(gate.is_outgoing_allowed("https://other.example/dav/"));  // the same refusal: logged once
  CHECK_FALSE(gate.is_outgoing_allowed("not a url"));
  CHECK(log_lines == std::vector<std::string>{"outgoing refused: other.example:443 (not set by the owner)",
                                              "outgoing refused: an address it can't read"});
  server_url = "https://new.example/dav/";
  CHECK(gate.is_outgoing_allowed("https://new.example/dav/"));
  CHECK_FALSE(gate.is_outgoing_allowed("https://old.example/dav/"));
  shared::OutgoingGate no_reader;
  CHECK_FALSE(no_reader.is_outgoing_allowed("https://new.example/dav/"));  // no reader: everything refused
}
