// Copied from esp32-music-display components/home_assistant/include/home_assistant/port/ha_connection.h at a4cb6b61; changed: no templates, covers, streamed resources, time zone or home location; post_resource, the status and the quiet window (kHaQuietMs) added
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_table.h"
#include "home_assistant/model/ws_protocol.h"
#include "shared/model/error.h"

namespace home_assistant {

using EntityCallback = std::function<void(const EntityState&)>;
using DoneCallback = std::function<void(shared::Result<void>)>;
using BytesCallback = std::function<void(shared::Result<std::vector<uint8_t>>)>;

enum class HaStatus { logged_out, connecting, connected, unreachable };

// The quiet window: states that arrive within this of Home Assistant accepting the socket are sent again
// (EntityState::is_resent), not changes from outside. After it HaService has sent again every state that changed while
// it was away; a state not sent is unchanged.
inline constexpr int64_t kHaQuietMs = 3000;

// The device's link to Home Assistant, as other slices see it. Callbacks run on the main loop. REST requests asked for
// before the connection starts (after Wi-Fi joins) wait until it does.
class HaConnection {
 public:
  virtual ~HaConnection() = default;
  // One watch per entity id and watcher: a watch replaces the same watcher's watch on that id; different watchers
  // of one id each get its changes. Callers that watch alone leave `watcher` empty.
  virtual void start_entity_watch(std::string_view entity_id, EntityCallback on_change,
                                  std::string_view watcher = {}) = 0;
  virtual void stop_entity_watch(std::string_view entity_id, std::string_view watcher = {}) = 0;
  virtual void send_service_call(const ServiceCall& call, DoneCallback on_done) = 0;
  // GET / POST (a JSON body) of `path` on Home Assistant's URL; the reply's body. log_path: what the HTTP client logs
  // instead of a path that holds something personal (HttpRequest::log_path); empty: the path.
  virtual void fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) = 0;
  virtual void post_resource(std::string path, std::string json_body, BytesCallback on_done,
                             std::string log_path = {}) = 0;
  // Once a connect attempt has failed it stays unreachable through every retry until a connect succeeds; connecting
  // is said only for the first attempt after boot, a new login or Wi-Fi back (R43).
  virtual HaStatus get_status() const = 0;
  std::function<void(HaStatus)> on_status_changed;
};

}  // namespace home_assistant
