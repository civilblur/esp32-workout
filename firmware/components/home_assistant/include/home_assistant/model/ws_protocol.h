// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/ws_protocol.h at a4cb6b61; changed: nothing
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "shared/model/error.h"
#include "shared/model/json.h"

namespace home_assistant {

// A Home Assistant action on one entity, e.g. media_player.media_next_track on media_player.kitchen, with at most one
// number in its data (media_player.volume_set's volume_level 0.45); empty data_name = no data.
struct ServiceCall {
  std::string domain;
  std::string service;
  std::string entity_id;
  std::string data_name = {};
  double data_value = 0;
};

enum class WsKind { auth_required, auth_ok, auth_invalid, result, event, pong, other };

// One message from Home Assistant's WebSocket API. `event` is its `event` member (null when none), a node of
// `document`, the parsed message kept with it: the event is parsed once, never printed back to text and parsed again.
struct WsMessage {
  WsKind kind = WsKind::other;
  int32_t id = 0;
  bool is_success = false;
  std::string error_code;
  shared::Json document;
  const cJSON* event = nullptr;
};

shared::Result<WsMessage> parse_ws_message(std::string_view text);  // protocol_invalid without a type
std::string encode_auth(std::string_view access_token);
std::string encode_subscribe_entities(int32_t id, std::span<const std::string_view> entity_ids);
std::string encode_unsubscribe(int32_t id, int32_t subscription_id);  // type unsubscribe_events
std::string encode_service_call(int32_t id, const ServiceCall& call);  // target.entity_id
std::string encode_ping(int32_t id);

}  // namespace home_assistant
