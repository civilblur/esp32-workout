// HaStart: see app/service/ha_start.h.
#include "app/service/ha_start.h"

#include <optional>
#include <string>

#include "sync/model/server_address.h"

namespace app {

void HaStart::start() {
  if (!is_normal()) return;
  ha_.read_stored_session();
  refresh_server_address();
}

void HaStart::set_link_up(bool is_up) {
  if (!is_normal()) return;
  if (is_up && !is_ha_started_) {
    is_ha_started_ = true;
    ha_.start();
  }
  ha_.set_network_up(is_up);
}

void HaStart::refresh_server_address() {
  if (!is_normal()) return;
  const std::optional<server_sync::ServerAddress> address = sync_.get_server_address();
  ha_.set_server_address(address ? server_sync::to_shown_text(*address) : std::string{});
}

}  // namespace app
