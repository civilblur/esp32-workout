#include "shared/model/error.h"

namespace shared {

std::string_view to_error_name(Error error) {
  switch (error) {
    case Error::input_invalid: return "input_invalid";
    case Error::not_found: return "not_found";
    case Error::storage_failed: return "storage_failed";
    case Error::network_unreachable: return "network_unreachable";
    case Error::tls_rejected: return "tls_rejected";
    case Error::auth_rejected: return "auth_rejected";
    case Error::remote_rejected: return "remote_rejected";
    case Error::rate_limited: return "rate_limited";
    case Error::protocol_invalid: return "protocol_invalid";
    case Error::too_large: return "too_large";
    case Error::unsupported: return "unsupported";
    case Error::newer_format: return "newer_format";
    case Error::storage_full: return "storage_full";
    case Error::busy: return "busy";
    case Error::outgoing_refused: return "outgoing_refused";
    case Error::timed_out: return "timed_out";
    case Error::forbidden: return "forbidden";
  }
  return "unknown";
}

}  // namespace shared
