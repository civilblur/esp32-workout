#pragma once

#include <expected>
#include <string_view>

namespace shared {

// The cause of a failure. Errors turn into words only at the edge (ui/ screens), from the copy table.
enum class Error {
  input_invalid,
  not_found,
  storage_failed,
  network_unreachable,
  tls_rejected,
  auth_rejected,  // Home Assistant turned the login or the token down
  remote_rejected,
  rate_limited,
  protocol_invalid,
  too_large,
  unsupported,
  newer_format,
  storage_full,  // the journal has no room
  busy,          // a write is in flight
  outgoing_refused,  // a destination not on the outgoing allowlist (shared/service/outgoing_gate.h): never sent
  timed_out,         // sent and connected, but no answer came within the time limit
  forbidden,  // Home Assistant answered 401 / 403 with a fresh token: this user may not (a non-admin's POST /api/states)
};

template <class T>
using Result = std::expected<T, Error>;

// The enum value's name, e.g. "input_invalid". For logs, never for UI text.
std::string_view to_error_name(Error error);

}  // namespace shared
