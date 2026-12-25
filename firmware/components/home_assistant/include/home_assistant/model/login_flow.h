// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/login_flow.h at a4cb6b61; changed: this device's client id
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

// The login form's errors that are about the Home Assistant URL; the form marks and focuses that field instead of
// repeating the URL.
inline constexpr std::string_view kUnreachableErrorText = "Can't reach Home Assistant";
inline constexpr std::string_view kCertificateErrorText = "Home Assistant's certificate isn't trusted";

// The login screen's error line, from the spec's Copy table (and the UI brief's copy delta). Known Home Assistant
// abort reasons read as plain English; an unknown one is named as given.
std::string make_login_error_text(shared::Error error, std::string_view error_code);

// Whether an error from make_login_error_text is about the Home Assistant URL (can't reach it, untrusted certificate).
bool is_ha_url_error_text(std::string_view error_text);

}  // namespace home_assistant
