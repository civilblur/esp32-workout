// Copied from esp32-music-display components/shared/include/shared/model/outgoing_allowlist.h at a4cb6b61; changed: no time servers or is_ipv4_address; this repo's destinations (GLOSSARY "Outgoing allowlist")
#pragma once

// The outgoing allowlist (GLOSSARY): the only hosts and ports a guarded client connects to are the ones the owner set
// (Home Assistant's URL, a login being made, the server address), built from the settings as they are now, never a
// fixed list. A destination is a host (a name or an address, lower case) with its port; a name is compared as a name
// (DNS is not asked here). Pure; shared/service/outgoing_gate.h checks requests against it.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/error.h"

namespace shared {

struct OutgoingDestination {
  std::string host;  // lower case, no trailing dot; an IPv6 address without its brackets
  uint16_t port = 0;

  bool operator==(const OutgoingDestination&) const = default;
};

struct OutgoingAllowlist {
  std::vector<OutgoingDestination> destinations;
};

// An address → its destination: a URL (http and ws: port 80, https and wss: 443, when it has none; a user name and
// password dropped) or `host[:port]` without a scheme (default_port when it has none; 0: a port is needed).
// input_invalid for another scheme, no host, or a port that is not 1–65535.
Result<OutgoingDestination> make_outgoing_destination(std::string_view address, uint16_t default_port = 0);

// `host:port`, an IPv6 host in brackets: what the refusal log shows (never a path, a query or a token).
std::string to_destination_text(const OutgoingDestination& destination);

// The refusal's log line: `outgoing refused: <host:port> (not set by the owner)`.
std::string to_outgoing_refused_text(const OutgoingDestination& destination);

// The owner's addresses (URLs or `host:port`) → the allowlist. Empty ones and ones that can't be read are left out
// (nothing is allowed for them).
OutgoingAllowlist make_outgoing_allowlist(std::span<const std::string> addresses);

// Whether the destination's host and port are both one of the allowlist's.
bool is_destination_allowed(const OutgoingAllowlist& allowlist, const OutgoingDestination& destination);

}  // namespace shared
