// Copied from esp32-music-display components/home_assistant/src/model/ws_protocol.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/ws_protocol.h"

#include <array>
#include <optional>
#include <utility>

#include "shared/model/json.h"

namespace home_assistant {

namespace {

constexpr std::array<std::pair<std::string_view, WsKind>, 6> kKindNames{{
    {"auth_required", WsKind::auth_required},
    {"auth_ok", WsKind::auth_ok},
    {"auth_invalid", WsKind::auth_invalid},
    {"result", WsKind::result},
    {"event", WsKind::event},
    {"pong", WsKind::pong},
}};

WsKind to_ws_kind(std::string_view type) {
  for (const auto& [name, kind] : kKindNames) {
    if (name == type) {
      return kind;
    }
  }
  return WsKind::other;
}

// A message object with its `id` and `type`; `id` is left out when 0 (the auth message has none).
shared::Json make_message(int32_t id, const char* type) {
  shared::Json message{cJSON_CreateObject()};
  if (id != 0) {
    cJSON_AddNumberToObject(message.get(), "id", id);
  }
  cJSON_AddStringToObject(message.get(), "type", type);
  return message;
}

}  // namespace

shared::Result<WsMessage> parse_ws_message(std::string_view text) {
  auto parsed = shared::parse_json(text);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  const cJSON* root = parsed->get();
  const std::optional<std::string> type = shared::get_json_string(root, "type");
  if (!type) {
    return std::unexpected(shared::Error::protocol_invalid);
  }
  WsMessage message;
  message.kind = to_ws_kind(*type);
  message.id = static_cast<int32_t>(shared::get_json_number(root, "id").value_or(0));
  message.is_success = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "success"));
  message.error_code =
      shared::get_json_string(cJSON_GetObjectItemCaseSensitive(root, "error"), "code").value_or("");
  message.event = cJSON_GetObjectItemCaseSensitive(root, "event");
  message.document = std::move(*parsed);
  return message;
}

std::string encode_auth(std::string_view access_token) {
  shared::Json message = make_message(0, "auth");
  cJSON_AddStringToObject(message.get(), "access_token", std::string{access_token}.c_str());
  return shared::to_json_text(*message);
}

std::string encode_subscribe_entities(int32_t id, std::span<const std::string_view> entity_ids) {
  shared::Json message = make_message(id, "subscribe_entities");
  cJSON* ids = cJSON_AddArrayToObject(message.get(), "entity_ids");
  for (const std::string_view entity_id : entity_ids) {
    cJSON_AddItemToArray(ids, cJSON_CreateString(std::string{entity_id}.c_str()));
  }
  return shared::to_json_text(*message);
}

std::string encode_unsubscribe(int32_t id, int32_t subscription_id) {
  shared::Json message = make_message(id, "unsubscribe_events");
  cJSON_AddNumberToObject(message.get(), "subscription", subscription_id);
  return shared::to_json_text(*message);
}

std::string encode_service_call(int32_t id, const ServiceCall& call) {
  shared::Json message = make_message(id, "call_service");
  cJSON_AddStringToObject(message.get(), "domain", call.domain.c_str());
  cJSON_AddStringToObject(message.get(), "service", call.service.c_str());
  cJSON* target = cJSON_AddObjectToObject(message.get(), "target");
  cJSON_AddStringToObject(target, "entity_id", call.entity_id.c_str());
  if (!call.data_name.empty()) {
    cJSON* data = cJSON_AddObjectToObject(message.get(), "service_data");
    cJSON_AddNumberToObject(data, call.data_name.c_str(), call.data_value);
  }
  return shared::to_json_text(*message);
}

std::string encode_ping(int32_t id) { return shared::to_json_text(*make_message(id, "ping")); }

}  // namespace home_assistant
