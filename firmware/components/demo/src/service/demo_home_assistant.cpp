// DemoHomeAssistant: see demo/demo_home_assistant.h.
#include "demo/demo_home_assistant.h"

#include <algorithm>
#include <utility>

#include "shared/model/json.h"

namespace demo {
namespace {

constexpr std::string_view kFlowId = "demo-flow";
constexpr std::string_view kDemoWsUrl = "ws://192.168.1.20:8123/api/websocket";

home_assistant::HttpResponse make_reply(int status, std::string_view body) {
  return {status, std::vector<uint8_t>(body.begin(), body.end())};
}

std::string make_form(std::string_view step_id, std::string_view error) {
  std::string errors = error.empty() ? "{}" : "{\"base\":\"" + std::string(error) + "\"}";
  return "{\"type\":\"form\",\"flow_id\":\"" + std::string(kFlowId) + "\",\"step_id\":\"" + std::string(step_id) +
         "\",\"errors\":" + errors + "}";
}

// EntityPicker.dc.html's entities, and a door sensor the presence picker leaves out.
constexpr std::string_view kStates =
    R"([{"entity_id":"script.workout_playlist","state":"off","attributes":{"friendly_name":"Workout playlist"}},)"
    R"({"entity_id":"script.shuffle_playlist","state":"off","attributes":{"friendly_name":"Shuffle playlist"}},)"
    R"({"entity_id":"scene.evening_lights","state":"2026-12-23T18:00:00+00:00",)"
    R"("attributes":{"friendly_name":"Evening lights"}},)"
    R"({"entity_id":"scene.workout","state":"unknown","attributes":{"friendly_name":"Workout scene"}},)"
    R"({"entity_id":"automation.open_blinds","state":"on","attributes":{"friendly_name":"Open blinds"}},)"
    R"({"entity_id":"button.restart_speaker","state":"unknown","attributes":{"friendly_name":"Restart speaker"}},)"
    R"({"entity_id":"binary_sensor.hallway_motion","state":"off",)"
    R"("attributes":{"friendly_name":"Hallway motion","device_class":"motion"}},)"
    R"({"entity_id":"binary_sensor.living_room_presence","state":"on",)"
    R"("attributes":{"friendly_name":"Living room presence","device_class":"presence"}},)"
    R"({"entity_id":"binary_sensor.office_occupancy","state":"off",)"
    R"("attributes":{"friendly_name":"Office occupancy","device_class":"occupancy"}},)"
    R"({"entity_id":"binary_sensor.front_door","state":"off",)"
    R"("attributes":{"friendly_name":"Front door","device_class":"door"}},)"
    R"({"entity_id":"light.living_room","state":"on","attributes":{"friendly_name":"Living room lights",)"
    R"("brightness":89,"supported_color_modes":["brightness"]}},)"
    R"({"entity_id":"light.hallway","state":"on","attributes":{"friendly_name":"Hallway switch",)"
    R"("supported_color_modes":["onoff"]}},)"
    R"({"entity_id":"media_player.living_room","state":"playing","attributes":{"friendly_name":"Living room speaker"}},)"
    R"({"entity_id":"media_player.kitchen","state":"idle","attributes":{"friendly_name":"Kitchen"}},)"
    R"({"entity_id":"media_player.bedroom","state":"unavailable","attributes":{"friendly_name":"Bedroom"}},)"
    R"({"entity_id":"tts.piper","state":"unknown","attributes":{"friendly_name":"Piper"}},)"
    R"({"entity_id":"tts.google_translate_en_com","state":"unknown",)"
    R"("attributes":{"friendly_name":"Google Translate en com"}}])";

constexpr std::string_view kServices =
    R"([{"domain":"light","services":{"turn_on":{"name":"Turn on"},"turn_off":{"name":"Turn off"}}},)"
    R"({"domain":"notify","services":{"notify":{"name":"Send a notification with notify"},)"
    R"("mobile_app_kitchen_tablet":{"name":"Send a notification via mobile_app_kitchen_tablet"},)"
    R"("persistent_notification":{"name":"Send a persistent notification"},)"
    R"("mobile_app_phone":{"name":"Send a notification via mobile_app_phone"}}}])";

constexpr size_t kHugeStatesBytes = 2 * 1024 * 1024 + 1;

// The living room speaker as its watch sees it: Midnight City by M83 at 2:14 of 4:03 when the demo clock starts
// (Thursday 24 December 2026, 09:41 Stockholm), volume 45 %, every control (previous 16, volume_set 4, pause 1, play
// 16384, next 32).
constexpr std::string_view kLivingRoomPlaying =
    R"({"s":"playing","a":{"media_title":"Midnight City","media_artist":"M83","media_duration":243,)"
    R"("media_position":134,"media_position_updated_at":"2026-12-24T08:41:00+00:00","volume_level":0.45,)"
    R"("supported_features":16437}})";

}  // namespace

DemoHomeAssistant::DemoHomeAssistant(shared::Scheduler& scheduler)
    : entity_states{{"light.living_room", R"({"s":"on","a":{"brightness":89,"supported_color_modes":["brightness"]}})"},
                    {"light.hallway", R"({"s":"on","a":{"supported_color_modes":["onoff"]}})"},
                    {"sun.sun", R"({"s":"above_horizon","a":{}})"},
                    {"binary_sensor.living_room_presence", R"({"s":"on","a":{"device_class":"presence"}})"},
                    {"binary_sensor.office_occupancy", R"({"s":"off","a":{"device_class":"occupancy"}})"},
                    {"media_player.living_room", std::string(kLivingRoomPlaying)}},
      scheduler_(scheduler) {}

void DemoHomeAssistant::send_entity_state(std::string_view entity_id, std::string compressed_state) {
  entity_states.insert_or_assign(std::string(entity_id), std::move(compressed_state));
  ws_.send_states({std::string(entity_id)});
}

void DemoHomeAssistant::drop_connection() {
  is_reachable = false;
  ws_.close_now();
}

home_assistant::HttpResponse DemoHomeAssistant::answer_login_step(std::string_view body) {
  const shared::Result<shared::Json> parsed = shared::parse_json(body);
  if (!parsed) return make_reply(400, "");
  const cJSON* root = parsed->get();
  if (const std::optional<std::string> code = shared::get_json_string(root, "code")) {
    if (*code != kDemoHaCode) return make_reply(200, make_form("mfa", "invalid_code"));
    return make_reply(200, R"({"type":"create_entry","result":"demo-code"})");
  }
  const std::optional<std::string> username = shared::get_json_string(root, "username");
  const std::optional<std::string> password = shared::get_json_string(root, "password");
  if (username != kDemoHaUsername || password != kDemoHaPassword) {
    return make_reply(200, make_form("init", "invalid_auth"));
  }
  if (asks_two_factor) return make_reply(200, make_form("mfa", ""));
  return make_reply(200, R"({"type":"create_entry","result":"demo-code"})");
}

home_assistant::HttpResponse DemoHomeAssistant::answer(const home_assistant::HttpRequest& request,
                                                       std::string_view path) {
  if (path == "/auth/login_flow") return make_reply(200, make_form("init", ""));
  if (path == "/auth/login_flow/" + std::string(kFlowId)) return answer_login_step(request.body);
  if (path == "/auth/token") {
    return make_reply(
        200, R"({"access_token":"demo-access","expires_in":1800,"refresh_token":"demo-refresh","token_type":"Bearer"})");
  }
  if (path == "/auth/revoke") return make_reply(200, "");
  if (path == "/api/states") {
    std::string states(kStates);
    for (uint32_t index = 1; index <= extra_scripts; ++index) {
      std::string number = std::to_string(index);
      number.insert(0, 3 - std::min<size_t>(3, number.size()), '0');
      states.insert(states.size() - 1, R"(,{"entity_id":"script.extra_)" + number + R"(","state":"off",)"
                                       R"("attributes":{"friendly_name":"Script )" + number + R"("}})");
    }
    if (!has_huge_states) return make_reply(200, states);
    std::string huge(states);
    huge.append(kHugeStatesBytes - huge.size(), ' ');
    return make_reply(200, huge);
  }
  if (path == "/api/services") return make_reply(200, kServices);
  constexpr std::string_view kStatesPrefix = "/api/states/";
  constexpr std::string_view kNotifyPrefix = "/api/services/notify/";
  if (request.method == home_assistant::HttpMethod::post && path.starts_with(kStatesPrefix)) {
    if (!is_admin) return make_reply(401, "401: Unauthorized");
    posted_states_.insert_or_assign(std::string(path.substr(kStatesPrefix.size())), request.body);
    return make_reply(200, request.body);
  }
  if (request.method == home_assistant::HttpMethod::post && path.starts_with(kNotifyPrefix)) {
    notifications_.push_back(std::string(path.substr(kNotifyPrefix.size())) + " " + request.body);
    return make_reply(200, "[]");
  }
  constexpr std::string_view kMediaPlayerPrefix = "/api/services/media_player/";
  if (request.method == home_assistant::HttpMethod::post && path.starts_with(kMediaPlayerPrefix)) {
    media_posts_.push_back(std::string(path.substr(kMediaPlayerPrefix.size())) + " " + request.body);
    return make_reply(200, "[]");
  }
  return make_reply(404, "");
}

void DemoHomeAssistant::Http::send_request(home_assistant::HttpRequest request,
                                           std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) {
  DemoHomeAssistant& owner = owner_;
  const bool is_ours = request.url.starts_with(kDemoHaUrl);
  const std::string path = is_ours ? request.url.substr(kDemoHaUrl.size()) : std::string();
  owner.request_lines_.push_back(
      (request.method == home_assistant::HttpMethod::post ? "POST " : "GET ") + (is_ours ? path : request.url));
  shared::Result<home_assistant::HttpResponse> reply = std::unexpected(shared::Error::network_unreachable);
  if (is_ours && owner.is_reachable) reply = owner.answer(request, path);
  if (reply && request.max_bytes > 0 && reply->body.size() > request.max_bytes) {
    reply = std::unexpected(shared::Error::too_large);
  }
  owner.scheduler_.post_delayed_job(owner.reply_delay_ms,
                                    [on_done = std::move(on_done), reply = std::move(reply)] { on_done(reply); });
}

void DemoHomeAssistant::Http::send_streamed_request(
    home_assistant::HttpRequest request, home_assistant::BodyStreamCallback,
    std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) {
  send_request(std::move(request), std::move(on_done));  // nothing streams here: the body comes whole
}

void DemoHomeAssistant::Ws::post(std::function<void()> then) {
  owner_.scheduler_.post_delayed_job(owner_.reply_delay_ms, [this, count = socket_count_, then = std::move(then)] {
    if (count == socket_count_) then();
  });
}

void DemoHomeAssistant::Ws::start_socket(std::string url, std::string) {
  ++socket_count_;
  if (!owner_.is_reachable || url != kDemoWsUrl) {
    post([this] {
      if (on_socket_closed) on_socket_closed(0);
    });
    return;
  }
  post([this] {
    if (on_socket_opened) on_socket_opened();
    if (on_text_received) on_text_received(R"({"type":"auth_required","ha_version":"2026.12.0"})");
  });
}

void DemoHomeAssistant::Ws::stop_socket() {
  ++socket_count_;
  subscription_id_ = 0;
}

void DemoHomeAssistant::Ws::close_now() {
  ++socket_count_;
  subscription_id_ = 0;
  post([this] {
    if (on_socket_closed) on_socket_closed(0);
  });
}

void DemoHomeAssistant::Ws::send_states(const std::vector<std::string>& entity_ids) {
  if (subscription_id_ == 0) return;
  std::string added;
  for (const std::string& id : entity_ids) {
    const auto state = owner_.entity_states.find(id);
    if (state == owner_.entity_states.end()) continue;
    if (std::find(subscribed_ids_.begin(), subscribed_ids_.end(), id) == subscribed_ids_.end()) continue;
    added += (added.empty() ? "" : ",") + ("\"" + id + "\":") + state->second;
  }
  if (added.empty()) return;
  const std::string event =
      R"({"id":)" + std::to_string(subscription_id_) + R"(,"type":"event","event":{"a":{)" + added + "}}}";
  post([this, event] {
    if (on_text_received) on_text_received(event);
  });
}

void DemoHomeAssistant::Ws::send_text(std::string text) {
  const shared::Result<shared::Json> parsed = shared::parse_json(text);
  if (!parsed) return;
  const std::optional<std::string> type = shared::get_json_string(parsed->get(), "type");
  if (type == "auth") {
    post([this] {
      if (on_text_received) on_text_received(R"({"type":"auth_ok","ha_version":"2026.12.0"})");
    });
    return;
  }
  const std::optional<double> id = shared::get_json_number(parsed->get(), "id");
  if (!id) return;
  if (type == "call_service") {
    const std::string domain = shared::get_json_string(parsed->get(), "domain").value_or("");
    const std::string service = shared::get_json_string(parsed->get(), "service").value_or("");
    const cJSON* target = cJSON_GetObjectItemCaseSensitive(parsed->get(), "target");
    const std::string entity_id = shared::get_json_string(target, "entity_id").value_or("");
    owner_.service_calls_.push_back(domain + "." + service + " " + entity_id);
    if (!owner_.answers_calls) return;  // no answer: the caller's own time limit ends it
  }
  const std::string result =
      R"({"id":)" + std::to_string(static_cast<int64_t>(*id)) + R"(,"type":"result","success":true,"result":null})";
  post([this, result] {
    if (on_text_received) on_text_received(result);
  });
  if (type == "unsubscribe_events") subscription_id_ = 0;
  if (type != "subscribe_entities") return;
  subscription_id_ = static_cast<int64_t>(*id);
  subscribed_ids_.clear();
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(parsed->get(), "entity_ids")) {
    if (cJSON_IsString(item)) subscribed_ids_.emplace_back(item->valuestring);
  }
  send_states(subscribed_ids_);
}

void DemoHomeAssistant::Discovery::fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) {
  const std::optional<std::string> found =
      owner_.is_discoverable ? std::optional<std::string>(kDemoHaUrl) : std::nullopt;
  owner_.scheduler_.post_delayed_job(owner_.search_ms, [on_done = std::move(on_done), found] { on_done(found); });
}

}  // namespace demo
