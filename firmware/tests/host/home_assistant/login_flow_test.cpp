// Copied from esp32-music-display tests/host/home_assistant/login_flow_test.cpp at a4cb6b61; changed: this device's client id, and a case that checks it; login errors as kinds
#include "home_assistant/model/login_flow.h"

#include <doctest/doctest.h>

#include "shared/model/json.h"

TEST_CASE("parse_login_step reads each HA login flow response") {
  using K = home_assistant::LoginStepKind;
  auto init = home_assistant::parse_login_step(R"({"type":"form","flow_id":"f1","step_id":"init","errors":{}})").value();
  CHECK(init.kind == K::credentials);
  CHECK(init.flow_id == "f1");
  CHECK(init.error_code.empty());
  auto bad = home_assistant::parse_login_step(
                 R"({"type":"form","flow_id":"f1","step_id":"init","errors":{"base":"invalid_auth"}})")
                 .value();
  CHECK(bad.kind == K::credentials);
  CHECK(bad.error_code == "invalid_auth");
  auto mfa = home_assistant::parse_login_step(R"({"type":"form","flow_id":"f1","step_id":"mfa","errors":{}})").value();
  CHECK(mfa.kind == K::two_factor);
  auto mfa_bad = home_assistant::parse_login_step(
                     R"({"type":"form","flow_id":"f1","step_id":"mfa","errors":{"base":"invalid_code"}})")
                     .value();
  CHECK(mfa_bad.error_code == "invalid_code");
  auto done = home_assistant::parse_login_step(R"({"type":"create_entry","result":"c0de"})").value();
  CHECK(done.kind == K::code_ready);
  CHECK(done.auth_code == "c0de");
  auto abort = home_assistant::parse_login_step(R"({"type":"abort","reason":"login_expired"})").value();
  CHECK(abort.kind == K::aborted);
  CHECK(abort.error_code == "login_expired");
  auto other = home_assistant::parse_login_step(
                   R"({"type":"form","flow_id":"f1","step_id":"select_mfa_module","errors":{}})")
                   .value();
  CHECK(other.kind == K::aborted);
  CHECK(other.error_code == "select_mfa_module");
  CHECK(home_assistant::parse_login_step(R"({"flow_id":"f1"})").error() == shared::Error::protocol_invalid);
}

TEST_CASE("parse_login_step rejects malformed responses") {
  CHECK(home_assistant::parse_login_step("nope").error() == shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_login_step(R"({"type":"form","step_id":"init"})").error() ==
        shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_login_step(R"({"type":"create_entry"})").error() == shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_login_step(R"({"type":"menu"})").error() == shared::Error::protocol_invalid);
}

TEST_CASE("encode_login_start names the client, the handler and the redirect uri") {
  auto json = shared::parse_json(home_assistant::encode_login_start()).value();
  CHECK(shared::get_json_string(json.get(), "client_id") == "http://sibyl-system-os.local/");
  CHECK(shared::get_json_string(json.get(), "redirect_uri") == "http://sibyl-system-os.local/auth_callback");
  const cJSON* handler = cJSON_GetObjectItemCaseSensitive(json.get(), "handler");
  REQUIRE(cJSON_GetArraySize(handler) == 2);
  CHECK(std::string{cJSON_GetArrayItem(handler, 0)->valuestring} == "homeassistant");
  CHECK(cJSON_IsNull(cJSON_GetArrayItem(handler, 1)));
}

TEST_CASE("encode_login_credentials and encode_login_two_factor carry the client id") {
  auto credentials = shared::parse_json(home_assistant::encode_login_credentials("caw", "p\"w")).value();
  CHECK(shared::get_json_string(credentials.get(), "client_id") == "http://sibyl-system-os.local/");
  CHECK(shared::get_json_string(credentials.get(), "username") == "caw");
  CHECK(shared::get_json_string(credentials.get(), "password") == "p\"w");
  auto two_factor = shared::parse_json(home_assistant::encode_login_two_factor("123456")).value();
  CHECK(shared::get_json_string(two_factor.get(), "client_id") == "http://sibyl-system-os.local/");
  CHECK(shared::get_json_string(two_factor.get(), "code") == "123456");
}

TEST_CASE("encode_code_exchange is form encoded with the client id") {
  CHECK(home_assistant::encode_code_exchange("a b") ==
        "grant_type=authorization_code&code=a%20b&client_id=http%3A%2F%2Fsibyl-system-os.local%2F");
}

TEST_CASE("encode_token_refresh is form encoded with the client id") {
  CHECK(home_assistant::encode_token_refresh("r+1") ==
        "grant_type=refresh_token&refresh_token=r%2B1&client_id=http%3A%2F%2Fsibyl-system-os.local%2F");
}

TEST_CASE("encode_form_value keeps unreserved characters only") {
  CHECK(home_assistant::encode_form_value("aZ09-._~") == "aZ09-._~");
  CHECK(home_assistant::encode_form_value("a&b=c/é") == "a%26b%3Dc%2F%C3%A9");
}

TEST_CASE("make_login_error names the cause") {
  using home_assistant::LoginErrorKind;
  using home_assistant::make_login_error;
  using shared::Error;
  CHECK(make_login_error(Error::network_unreachable, "").kind == LoginErrorKind::unreachable);
  CHECK(make_login_error(Error::tls_rejected, "").kind == LoginErrorKind::certificate);
  CHECK(make_login_error(Error::storage_failed, "").kind == LoginErrorKind::storage_failed);
  CHECK(make_login_error(Error::auth_rejected, "invalid_auth").kind == LoginErrorKind::wrong_credentials);
  CHECK(make_login_error(Error::auth_rejected, "invalid_code").kind == LoginErrorKind::wrong_code);
  CHECK(home_assistant::is_ha_url_error(make_login_error(Error::tls_rejected, "").kind));
  CHECK_FALSE(home_assistant::is_ha_url_error(LoginErrorKind::wrong_code));
}

TEST_CASE("make_login_error gives known abort reasons their kind, names an unknown one, and only Home Assistant's") {
  using home_assistant::LoginErrorKind;
  using home_assistant::make_login_error;
  using shared::Error;
  CHECK(make_login_error(Error::remote_rejected, "user_not_allowed").kind == LoginErrorKind::not_allowed);
  CHECK(make_login_error(Error::remote_rejected, "login_expired").kind == LoginErrorKind::expired);
  const home_assistant::LoginError odd = make_login_error(Error::remote_rejected, "odd_reason");
  CHECK(odd.kind == LoginErrorKind::refused);
  CHECK(odd.reason == "odd_reason");
  // Without Home Assistant's own code: no internal error name for a screen.
  for (const Error error : {Error::remote_rejected, Error::protocol_invalid, Error::too_large, Error::outgoing_refused}) {
    const home_assistant::LoginError plain = make_login_error(error, "");
    CHECK(plain.kind == LoginErrorKind::failed);
    CHECK(plain.reason.empty());
  }
}

TEST_CASE("encode_login_start sends this device's client id") {
  CHECK(home_assistant::encode_login_start().find("http://sibyl-system-os.local/") != std::string::npos);
}
