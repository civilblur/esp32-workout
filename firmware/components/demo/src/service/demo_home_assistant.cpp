// DemoHomeAssistant: see demo/demo_home_assistant.h.
#include "demo/demo_home_assistant.h"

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

}  // namespace

DemoHomeAssistant::DemoHomeAssistant(shared::Scheduler& scheduler) : scheduler_(scheduler) {}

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

void DemoHomeAssistant::Ws::stop_socket() { ++socket_count_; }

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
  const std::string result =
      R"({"id":)" + std::to_string(static_cast<int64_t>(*id)) + R"(,"type":"result","success":true,"result":null})";
  post([this, result] {
    if (on_text_received) on_text_received(result);
  });
}

void DemoHomeAssistant::Discovery::fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) {
  const std::optional<std::string> found =
      owner_.is_discoverable ? std::optional<std::string>(kDemoHaUrl) : std::nullopt;
  owner_.scheduler_.post_delayed_job(owner_.search_ms, [on_done = std::move(on_done), found] { on_done(found); });
}

}  // namespace demo
