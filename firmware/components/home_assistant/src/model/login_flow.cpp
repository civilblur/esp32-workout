// Copied from esp32-music-display components/home_assistant/src/model/login_flow.cpp at a4cb6b61; changed: login errors as kinds, not English; storage_failed
#include "home_assistant/model/login_flow.h"

#include <array>
#include <optional>

#include "shared/model/json.h"

namespace home_assistant {

namespace {

shared::Json make_login_body() {
  shared::Json body{cJSON_CreateObject()};
  cJSON_AddStringToObject(body.get(), "client_id", std::string{kClientId}.c_str());
  return body;
}

std::string to_body_text(const shared::Json& body) { return shared::to_json_text(*body); }

bool is_unreserved(unsigned char character) {
  return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') ||
         (character >= '0' && character <= '9') || character == '-' || character == '.' || character == '_' ||
         character == '~';
}

}  // namespace

std::string encode_login_start() {
  shared::Json body = make_login_body();
  cJSON* handler = cJSON_AddArrayToObject(body.get(), "handler");
  cJSON_AddItemToArray(handler, cJSON_CreateString("homeassistant"));
  cJSON_AddItemToArray(handler, cJSON_CreateNull());
  cJSON_AddStringToObject(body.get(), "redirect_uri", std::string{kRedirectUri}.c_str());
  return to_body_text(body);
}

std::string encode_login_credentials(std::string_view username, std::string_view password) {
  shared::Json body = make_login_body();
  cJSON_AddStringToObject(body.get(), "username", std::string{username}.c_str());
  cJSON_AddStringToObject(body.get(), "password", std::string{password}.c_str());
  return to_body_text(body);
}

std::string encode_login_two_factor(std::string_view code) {
  shared::Json body = make_login_body();
  cJSON_AddStringToObject(body.get(), "code", std::string{code}.c_str());
  return to_body_text(body);
}

shared::Result<LoginStep> parse_login_step(std::string_view json) {
  auto parsed = shared::parse_json(json);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  const cJSON* root = parsed->get();
  const std::optional<std::string> type = shared::get_json_string(root, "type");
  if (!type) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  if (*type == "form") {
    const std::optional<std::string> flow_id = shared::get_json_string(root, "flow_id");
    const std::optional<std::string> step_id = shared::get_json_string(root, "step_id");
    if (!flow_id || !step_id) {
      return std::unexpected(shared::Error::protocol_invalid);
    }
    LoginStep step{LoginStepKind::credentials, *flow_id, {}, {}};
    step.error_code =
        shared::get_json_string(cJSON_GetObjectItemCaseSensitive(root, "errors"), "base").value_or("");
    if (*step_id == "mfa") {
      step.kind = LoginStepKind::two_factor;
    } else if (*step_id != "init") {
      step.kind = LoginStepKind::aborted;
      step.error_code = *step_id;
    }
    return step;
  }
  if (*type == "create_entry") {
    const std::optional<std::string> auth_code = shared::get_json_string(root, "result");
    if (!auth_code) {
      return std::unexpected(shared::Error::protocol_invalid);
    }
    return LoginStep{LoginStepKind::code_ready, {}, *auth_code, {}};
  }
  if (*type == "abort") {
    return LoginStep{LoginStepKind::aborted, {}, {}, shared::get_json_string(root, "reason").value_or("abort")};
  }
  return std::unexpected(shared::Error::protocol_invalid);
}

std::string encode_code_exchange(std::string_view auth_code) {
  return "grant_type=authorization_code&code=" + encode_form_value(auth_code) +
         "&client_id=" + encode_form_value(kClientId);
}

std::string encode_token_refresh(std::string_view refresh_token) {
  return "grant_type=refresh_token&refresh_token=" + encode_form_value(refresh_token) +
         "&client_id=" + encode_form_value(kClientId);
}

std::string encode_form_value(std::string_view value) {
  constexpr std::array<char, 16> kHexDigits{'0', '1', '2', '3', '4', '5', '6', '7',
                                            '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
  std::string encoded;
  encoded.reserve(value.size());
  for (const char raw : value) {
    const auto character = static_cast<unsigned char>(raw);
    if (is_unreserved(character)) {
      encoded += raw;
    } else {
      encoded += '%';
      encoded += kHexDigits[character >> 4];
      encoded += kHexDigits[character & 0x0F];
    }
  }
  return encoded;
}

LoginError make_login_error(shared::Error error, std::string_view error_code) {
  switch (error) {
    case shared::Error::network_unreachable:
      return {LoginErrorKind::unreachable};
    case shared::Error::tls_rejected:
      return {LoginErrorKind::certificate};
    case shared::Error::storage_failed:
      return {LoginErrorKind::storage_failed};
    default:
      break;
  }
  if (error_code == "invalid_auth") return {LoginErrorKind::wrong_credentials};
  if (error_code == "invalid_code") return {LoginErrorKind::wrong_code};
  if (error_code == "user_not_allowed" || error_code == "not_allowed") return {LoginErrorKind::not_allowed};
  if (error_code == "login_expired" || error_code == "invalid_flow") return {LoginErrorKind::expired};
  if (error_code.empty()) return {LoginErrorKind::failed};  // to_error_name is for logs, never for a screen
  return {LoginErrorKind::refused, std::string{error_code}};
}

bool is_ha_url_error(LoginErrorKind kind) {
  return kind == LoginErrorKind::unreachable || kind == LoginErrorKind::certificate;
}

}  // namespace home_assistant
