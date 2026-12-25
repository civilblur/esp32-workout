// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/ha_session.h at a4cb6b61; changed: comments without the pattern lock
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace home_assistant {

// Refresh the access token when it expires within this many seconds.
inline constexpr int64_t kTokenRefreshMarginS = 60;

// What the device keeps after logging in. Never the password.
struct HaSession {
  std::string ha_url;
  std::string username;
  std::string access_token;
  std::string refresh_token;
  int64_t expires_at_s = 0;  // Unix seconds when access_token expires
};

// `/auth/token` answer to a code exchange → session. protocol_invalid without both tokens and expires_in.
shared::Result<HaSession> parse_token_response(std::string_view json, std::string_view ha_url,
                                               std::string_view username, int64_t now_s);

// `/auth/token` answer to a refresh → session with the new access token; keeps the refresh token.
shared::Result<HaSession> apply_refresh_response(HaSession session, std::string_view json, int64_t now_s);

bool is_access_token_stale(const HaSession& session, int64_t now_s);
// /auth/token turned the refresh token down for good: 400, 401 or 403 with Home Assistant's own error,
// `invalid_grant` (revoked or unknown) or `access_denied` (user inactive). Any other refusal (a proxy, a firewall, an
// IP ban page) is not a logout: the device keeps the session and tries again later (24/7 audit).
bool is_session_revoked(int http_status, std::string_view body);

// Where and as whom the device logs in; the login form opens filled in with them.
struct HaLogin {
  std::string ha_url;
  std::string username;

  bool operator==(const HaLogin&) const = default;
};

// The old value of key `session` (before the split): URL, username, both tokens and the expiry in one JSON. Still
// read (parse_session_record), never written by the device; the tests and the simulator store it.
std::string encode_session_record(const HaSession& session);
shared::Result<HaSession> parse_session_record(std::string_view text);

// The plain value of key `login`: {"ha_url", "username"}. protocol_invalid without a URL.
std::string encode_login_record(const HaSession& session);
shared::Result<HaLogin> parse_login_record(std::string_view text);

// The value of key `tokens`: {"access_token", "refresh_token", "expires_at_s"}.
std::string encode_token_record(const HaSession& session);

// `login` and `tokens` → session. protocol_invalid without a URL or a refresh token.
shared::Result<HaSession> parse_session_record(std::string_view login_text, std::string_view token_text);

}  // namespace home_assistant
