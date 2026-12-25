// Copied from esp32-music-display components/home_assistant/src/model/ha_session.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/ha_session.h"

#include <optional>

#include "shared/model/json.h"

namespace home_assistant {

namespace {

struct AccessGrant {
  std::string access_token;
  int64_t expires_at_s;
};

shared::Result<AccessGrant> parse_access_grant(const cJSON* root, int64_t now_s) {
  const std::optional<std::string> access_token = shared::get_json_string(root, "access_token");
  const std::optional<double> expires_in_s = shared::get_json_number(root, "expires_in");
  if (!access_token || !expires_in_s) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  return AccessGrant{*access_token, now_s + static_cast<int64_t>(*expires_in_s)};
}

}  // namespace

shared::Result<HaSession> parse_token_response(std::string_view json, std::string_view ha_url,
                                               std::string_view username, int64_t now_s) {
  auto parsed = shared::parse_json(json);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  auto grant = parse_access_grant(parsed->get(), now_s);
  const std::optional<std::string> refresh_token = shared::get_json_string(parsed->get(), "refresh_token");
  if (!grant || !refresh_token) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  return HaSession{std::string{ha_url}, std::string{username}, grant->access_token, *refresh_token,
                   grant->expires_at_s};
}

shared::Result<HaSession> apply_refresh_response(HaSession session, std::string_view json, int64_t now_s) {
  auto parsed = shared::parse_json(json);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  auto grant = parse_access_grant(parsed->get(), now_s);
  if (!grant) {
    return std::unexpected(grant.error());
  }
  session.access_token = grant->access_token;
  session.expires_at_s = grant->expires_at_s;
  return session;
}

bool is_access_token_stale(const HaSession& session, int64_t now_s) {
  return now_s >= session.expires_at_s - kTokenRefreshMarginS;
}

bool is_session_revoked(int http_status, std::string_view body) {
  if (http_status != 400 && http_status != 401 && http_status != 403) return false;
  const auto parsed = shared::parse_json(body);
  if (!parsed) return false;
  const std::optional<std::string> error = shared::get_json_string(parsed->get(), "error");
  return error == "invalid_grant" || error == "access_denied";
}

std::string encode_session_record(const HaSession& session) {
  shared::Json record{cJSON_CreateObject()};
  cJSON_AddStringToObject(record.get(), "ha_url", session.ha_url.c_str());
  cJSON_AddStringToObject(record.get(), "username", session.username.c_str());
  cJSON_AddStringToObject(record.get(), "access_token", session.access_token.c_str());
  cJSON_AddStringToObject(record.get(), "refresh_token", session.refresh_token.c_str());
  cJSON_AddNumberToObject(record.get(), "expires_at_s", static_cast<double>(session.expires_at_s));
  return shared::to_json_text(*record);
}

shared::Result<HaSession> parse_session_record(std::string_view text) {
  auto parsed = shared::parse_json(text);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  const cJSON* root = parsed->get();
  const std::optional<std::string> ha_url = shared::get_json_string(root, "ha_url");
  const std::optional<std::string> refresh_token = shared::get_json_string(root, "refresh_token");
  if (!ha_url || !refresh_token || ha_url->empty() || refresh_token->empty()) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  return HaSession{*ha_url, shared::get_json_string(root, "username").value_or(""),
                   shared::get_json_string(root, "access_token").value_or(""), *refresh_token,
                   static_cast<int64_t>(shared::get_json_number(root, "expires_at_s").value_or(0))};
}

std::string encode_login_record(const HaSession& session) {
  shared::Json record{cJSON_CreateObject()};
  cJSON_AddStringToObject(record.get(), "ha_url", session.ha_url.c_str());
  cJSON_AddStringToObject(record.get(), "username", session.username.c_str());
  return shared::to_json_text(*record);
}

shared::Result<HaLogin> parse_login_record(std::string_view text) {
  auto parsed = shared::parse_json(text);
  if (!parsed) return std::unexpected(parsed.error());
  const std::optional<std::string> ha_url = shared::get_json_string(parsed->get(), "ha_url");
  if (!ha_url || ha_url->empty()) return std::unexpected(shared::Error::protocol_invalid);
  return HaLogin{*ha_url, shared::get_json_string(parsed->get(), "username").value_or("")};
}

std::string encode_token_record(const HaSession& session) {
  shared::Json record{cJSON_CreateObject()};
  cJSON_AddStringToObject(record.get(), "access_token", session.access_token.c_str());
  cJSON_AddStringToObject(record.get(), "refresh_token", session.refresh_token.c_str());
  cJSON_AddNumberToObject(record.get(), "expires_at_s", static_cast<double>(session.expires_at_s));
  return shared::to_json_text(*record);
}

shared::Result<HaSession> parse_session_record(std::string_view login_text, std::string_view token_text) {
  const shared::Result<HaLogin> login = parse_login_record(login_text);
  if (!login) return std::unexpected(login.error());
  auto parsed = shared::parse_json(token_text);
  if (!parsed) return std::unexpected(parsed.error());
  const cJSON* root = parsed->get();
  const std::optional<std::string> refresh_token = shared::get_json_string(root, "refresh_token");
  if (!refresh_token || refresh_token->empty()) return std::unexpected(shared::Error::protocol_invalid);
  return HaSession{login->ha_url, login->username, shared::get_json_string(root, "access_token").value_or(""),
                   *refresh_token, static_cast<int64_t>(shared::get_json_number(root, "expires_at_s").value_or(0))};
}

}  // namespace home_assistant
