// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/login_flow.h at a4cb6b61; changed: this device's client id; login errors as kinds, not English (the page maps them to copy rows)
#pragma once

#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace home_assistant {

// This device's identity in Home Assistant's login flow (like the mobile app's).
inline constexpr std::string_view kClientId = "http://sibyl-system-os.local/";
inline constexpr std::string_view kRedirectUri = "http://sibyl-system-os.local/auth_callback";

enum class LoginStepKind { credentials, two_factor, code_ready, aborted };

// One answer from `/auth/login_flow`. `error_code` is Home Assistant's `errors.base` on a form, the `reason` of an
// abort, or the step id of a step this device does not support.
struct LoginStep {
  LoginStepKind kind;
  std::string flow_id;
  std::string auth_code;
  std::string error_code;
};

std::string encode_login_start();  // JSON: client_id, handler ["homeassistant", null], redirect_uri
std::string encode_login_credentials(std::string_view username, std::string_view password);  // JSON
std::string encode_login_two_factor(std::string_view code);                                    // JSON
shared::Result<LoginStep> parse_login_step(std::string_view json);                             // protocol_invalid

// Form bodies for `/auth/token`.
std::string encode_code_exchange(std::string_view auth_code);
std::string encode_token_refresh(std::string_view refresh_token);
std::string encode_form_value(std::string_view value);  // RFC 3986 unreserved kept, the rest %XX

// Why a login failed, for the login form's error line (the page maps it to a copy row). Known Home Assistant abort
// reasons get their own kind; an unknown one is refused, named as Home Assistant gave it. Without Home Assistant's own
// code, an error is named only when the owner can act on it (unreachable, certificate, storage); else failed: an
// internal error name never reaches a screen.
enum class LoginErrorKind {
  unreachable,        // can't reach Home Assistant (the URL is wrong, or it is down)
  certificate,        // Home Assistant's certificate isn't trusted
  wrong_credentials,  // invalid_auth
  wrong_code,         // invalid_code: the two-factor step may be tried again
  not_allowed,        // user_not_allowed, not_allowed
  expired,            // login_expired, invalid_flow
  refused,            // another Home Assistant error code or abort reason: `reason` holds it
  failed,             // no code from Home Assistant (a refused token exchange, an unreadable reply, …)
  storage_failed,     // logged in, but the session could not be stored
};

struct LoginError {
  LoginErrorKind kind = LoginErrorKind::failed;
  std::string reason = {};  // refused: Home Assistant's error code or abort reason, as it sent it
};

LoginError make_login_error(shared::Error error, std::string_view error_code);

// Whether a login error is about the Home Assistant URL (can't reach it, untrusted certificate): the form marks that
// field instead of the credentials.
bool is_ha_url_error(LoginErrorKind kind);

}  // namespace home_assistant
