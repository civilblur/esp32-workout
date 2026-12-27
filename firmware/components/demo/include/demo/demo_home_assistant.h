#pragma once
// Home Assistant in memory, for the simulator: its login flow, its token endpoint, its WebSocket and its mDNS answer,
// behind HaService's three ports. It answers at kDemoHaUrl only (anything else is network_unreachable), after
// reply_delay_ms, on the scheduler: POST /auth/login_flow (start, credentials, the two-factor code), /auth/token (code
// exchange and refresh), /auth/revoke; GET /api/states (the entity pickers' scripts, scenes, automation, button,
// binary sensors, lights, media players and tts voices) and /api/services (four notify services); POST /api/states/<entity id>
// (kept in posted_states; 401 when is_admin is false, as Home Assistant answers a user who is not an administrator),
// /api/services/notify/<name> (kept in notifications) and /api/services/media_player/<service> (kept in
// media_posts); the socket's auth_required →
// auth_ok, a success for every command (a call_service is kept in service_calls; answers_calls false leaves it
// unanswered), and for subscribe_entities the states it holds of the ids asked for (entity_states), then each one
// send_entity_state changes. A reply longer than the request's max_bytes fails with too_large, as the
// device's HTTP client does. The credentials are kDemoHaUsername / kDemoHaPassword, the code kDemoHaCode. Nothing here
// logs; request lines hold no body.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/port/ha_discovery.h"
#include "home_assistant/port/http_client.h"
#include "shared/port/scheduler.h"
#include "shared/port/ws_client.h"

namespace demo {

inline constexpr std::string_view kDemoHaUrl = "http://192.168.1.20:8123";
inline constexpr std::string_view kDemoHaUsername = "anna";
inline constexpr std::string_view kDemoHaPassword = "workout";
inline constexpr std::string_view kDemoHaCode = "417209";

class DemoHomeAssistant {
 public:
  explicit DemoHomeAssistant(shared::Scheduler& scheduler);
  DemoHomeAssistant(const DemoHomeAssistant&) = delete;
  DemoHomeAssistant& operator=(const DemoHomeAssistant&) = delete;

  home_assistant::HttpClient& get_http() { return http_; }
  shared::WsClient& get_ws() { return ws_; }
  home_assistant::HaDiscovery& get_discovery() { return discovery_; }

  bool is_reachable = true;       // false: every request and socket fails as an unreachable host would
  bool asks_two_factor = false;   // the right credentials get the `mfa` step
  bool is_discoverable = true;    // mDNS finds kDemoHaUrl (else nothing)
  bool has_huge_states = false;   // /api/states is longer than 2 MB (a very large install): too_large
  uint32_t extra_scripts = 0;     // that many more scripts in /api/states ("Script 001", …): a long picker
  uint32_t reply_delay_ms = 300;  // each HTTP reply and socket message
  uint32_t search_ms = 1500;      // FIND's search
  bool answers_calls = true;      // false: a call_service gets no answer (a Home Assistant that hangs)
  bool is_admin = true;           // false: POST /api/states/<entity id> answers 401

  // The socket's entity states, by id, as Home Assistant's compressed state ({"s":"on","a":{"brightness":89}}): to
  // start with the living room lights at 35 % (89 of 255), the hallway switch (on or off only) on, sun.sun above the
  // horizon, the living room presence sensor on (someone there), the office occupancy sensor off and the living room
  // speaker playing Midnight City.
  std::map<std::string, std::string, std::less<>> entity_states;
  // Changes one and sends it to a live subscription that holds its id.
  void send_entity_state(std::string_view entity_id, std::string compressed_state);
  // Home Assistant goes away with the socket open: unreachable from now on, and the socket closes.
  void drop_connection();

  // "POST /auth/login_flow", … in order (no bodies: they hold the password and the tokens).
  const std::vector<std::string>& get_request_lines() const { return request_lines_; }
  // The socket's call_service commands in order: "script.turn_on script.workout_playlist".
  const std::vector<std::string>& get_service_calls() const { return service_calls_; }
  // The states posted (an administrator's), by entity id: the last body of each.
  const std::map<std::string, std::string, std::less<>>& get_posted_states() const { return posted_states_; }
  // The notify actions' posts in order: "mobile_app_phone {\"message\":\"Train today\"}".
  const std::vector<std::string>& get_notifications() const { return notifications_; }
  // The media_player service posts in order (the rest alarm's): "play_media {…}", "media_stop {…}".
  const std::vector<std::string>& get_media_posts() const { return media_posts_; }

 private:
  class Http final : public home_assistant::HttpClient {
   public:
    explicit Http(DemoHomeAssistant& owner) : owner_(owner) {}
    void send_request(home_assistant::HttpRequest request,
                      std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) override;
    void send_streamed_request(home_assistant::HttpRequest request, home_assistant::BodyStreamCallback on_body_streamed,
                               std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) override;

   private:
    DemoHomeAssistant& owner_;
  };

  class Ws final : public shared::WsClient {
   public:
    explicit Ws(DemoHomeAssistant& owner) : owner_(owner) {}
    void start_socket(std::string url, std::string bearer_token = {}) override;
    void stop_socket() override;
    void send_text(std::string text) override;
    void send_states(const std::vector<std::string>& entity_ids);  // to the live subscription, those it holds
    void close_now();

   private:
    void post(std::function<void()> then);  // dropped when the socket is stopped or started again meanwhile
    DemoHomeAssistant& owner_;
    uint32_t socket_count_ = 0;
    int64_t subscription_id_ = 0;  // the live subscribe_entities; 0: none
    std::vector<std::string> subscribed_ids_;
  };

  class Discovery final : public home_assistant::HaDiscovery {
   public:
    explicit Discovery(DemoHomeAssistant& owner) : owner_(owner) {}
    void fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) override;

   private:
    DemoHomeAssistant& owner_;
  };

  home_assistant::HttpResponse answer(const home_assistant::HttpRequest& request, std::string_view path);
  home_assistant::HttpResponse answer_login_step(std::string_view body);

  shared::Scheduler& scheduler_;
  Http http_{*this};
  Ws ws_{*this};
  Discovery discovery_{*this};
  std::vector<std::string> request_lines_;
  std::vector<std::string> service_calls_;
  std::map<std::string, std::string, std::less<>> posted_states_;
  std::vector<std::string> notifications_;
  std::vector<std::string> media_posts_;
};

}  // namespace demo
