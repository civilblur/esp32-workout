// Copied from esp32-music-display tests/host/home_assistant/login_flow_test.cpp at a4cb6b61; changed: this device's client id, and a case that checks it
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

TEST_CASE("make_login_error_text names the cause") {
  using shared::Error;
  CHECK(home_assistant::make_login_error_text(Error::network_unreachable, "") == "Can't reach Home Assistant");
  CHECK(home_assistant::make_login_error_text(Error::tls_rejected, "") ==
        "Home Assistant's certificate isn't trusted");
  CHECK(home_assistant::make_login_error_text(Error::auth_rejected, "invalid_auth") == "Wrong username or password");
  CHECK(home_assistant::make_login_error_text(Error::auth_rejected, "invalid_code") == "Wrong code");
  CHECK(home_assistant::is_ha_url_error_text(home_assistant::make_login_error_text(Error::tls_rejected, "")));
  CHECK_FALSE(home_assistant::is_ha_url_error_text("Wrong code"));
}

TEST_CASE("make_login_error_text puts known abort reasons in plain English") {
  using shared::Error;
  CHECK(home_assistant::make_login_error_text(Error::remote_rejected, "user_not_allowed") ==
        "User isn't allowed to log in");
  CHECK(home_assistant::make_login_error_text(Error::remote_rejected, "login_expired") ==
        "Login took too long, try again");
  CHECK(home_assistant::make_login_error_text(Error::remote_rejected, "odd_reason") ==
        "Home Assistant refused the login: odd_reason");
  CHECK(home_assistant::make_login_error_text(Error::remote_rejected, "") ==
        "Home Assistant refused the login: remote_rejected");
}

TEST_CASE("encode_login_start sends this device's client id") {
  CHECK(home_assistant::encode_login_start().find("http://sibyl-system-os.local/") != std::string::npos);
}
