#pragma once

// Included by the compiler before esp_websocket_client's own sources (the top CMakeLists.txt, -include; nothing here
// includes it). The component follows a 3xx answer to its upgrade, with the Authorization header, to whatever host the
// reply names, and has no option against it: its one connect call goes through here, so a 3xx is a failed connect
// (EspWsClient reports it as a refused upgrade). C, as the component.

#include "esp_transport.h"

static inline int connect_websocket_without_redirect(esp_transport_handle_t transport, const char* host, int port,
                                                     int timeout_ms) {
  const int result = esp_transport_connect(transport, host, port, timeout_ms);
  if (result >= 300) {
    esp_transport_close(transport);
    return -1;
  }
  return result;
}

#define esp_transport_connect connect_websocket_without_redirect
